// The startup check of the database (runtime.md §3.5 step 5).
#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "persistence/database.hpp"
#include "persistence/db_error.hpp"
#include "persistence/postgres_verify.hpp"
#include "persistence/schema_reference.hpp"
#include "persistence/value_codec.hpp"
#include "support/fake_database.hpp"
#include "support/test.hpp"

using namespace aedilis::persistence;
using aedilis::testing::FakePool;

namespace {

// What the fake server holds. The default is a database the service accepts.
struct ServerState {
	std::string database = "aedilis";
	std::string role = "aedilis_app";
	std::string_view missing_column;	// "table.column" left out of information_schema
	std::optional<std::string> receipt = std::string(64, 'a');
};

void answer_columns(const ServerState& state, portus::DbResult& result) {
	result.describe({{"table_name", kOidName}, {"column_name", kOidName}, {"udt_name", kOidName}});
	for (const SchemaColumn& column : service_schema()) {
		if (std::string(column.table) + "." + std::string(column.column) == state.missing_column) continue;
		result.append({column.table, column.column, column.udt});
	}
	result.append({"aedilis_transfer_receipt", "artifact_sha256", "text"});
}

std::shared_ptr<FakePool> server(ServerState state) {
	return std::make_shared<FakePool>([state = std::move(state)](const portus::DbQuery& query, portus::DbResult& result) {
		if (query.sql.starts_with("SELECT current_database()")) {
			aedilis::testing::answer(result, {{"database", kOidName}, {"role", kOidName}}, {{state.database, state.role}});
		} else if (query.sql.contains("information_schema.columns")) {
			answer_columns(state, result);
		} else if (query.sql.contains("aedilis_transfer_receipt")) {
			result.describe({{"artifact_sha256", kOidText}});
			if (state.receipt) result.append({*state.receipt});
		}
	});
}

void verify(const std::shared_ptr<FakePool>& pool) {
	Database database(pool);
	verify_postgres(database);
}

}

AEDILIS_TEST(an_approved_database_is_accepted) {
	const auto pool = server({});
	verify(pool);
	const std::vector<std::string> log = pool->log();
	// The only DDL, in a transaction that holds the advisory lock.
	const auto ddl = std::ranges::find_if(log, [](const std::string& sql) { return sql.starts_with("CREATE TABLE"); });
	CHECK(ddl != log.end() && *ddl ==
		"CREATE TABLE IF NOT EXISTS meeting_glab_handoff (\n"
		"  meeting_id TEXT PRIMARY KEY REFERENCES meeting_poll(id), snapshot_json TEXT NOT NULL\n)");
	CHECK(std::ranges::contains(log, "SELECT pg_advisory_xact_lock(17502, 2)"));
	CHECK(std::ranges::count_if(log, [](const std::string& sql) { return sql.starts_with("CREATE"); }) == 1);
}

AEDILIS_TEST(another_database_or_role_is_refused_before_the_ddl) {
	for (const ServerState& state : {ServerState{.database = "cernere"}, ServerState{.role = "postgres"}}) {
		const auto pool = server(state);
		CHECK_THROWS_MESSAGE((verify(pool), 0), DatabaseNotApproved,
			"Ae PostgreSQL database or role does not match the approved target");
		CHECK(!std::ranges::contains(pool->log(), "BEGIN"));
	}
}

AEDILIS_TEST(a_missing_column_is_refused) {
	for (const std::string_view column : {"facility_cache.facility_id", "attendance.assurance",
			"meeting_facility_reservation.reservation_id"}) {
		CHECK_THROWS_MESSAGE((verify(server({.missing_column = column})), 0), DatabaseNotApproved,
			"Ae PostgreSQL schema is incomplete; apply the approved service migration before starting");
	}
}

AEDILIS_TEST(a_missing_or_malformed_receipt_is_refused) {
	for (const std::optional<std::string>& receipt : {std::optional<std::string>(), std::optional(std::string(63, 'a')),
			std::optional(std::string(64, 'A')), std::optional(std::string(65, 'a'))}) {
		ServerState state;
		state.receipt = receipt;
		CHECK_THROWS_MESSAGE((verify(server(state)), 0), DatabaseNotApproved,
			"Ae PostgreSQL data transfer receipt is missing");
	}
}

AEDILIS_TEST(an_unreachable_database_is_a_database_error) {
	const auto pool = std::make_shared<FakePool>(
		[](const portus::DbQuery&, portus::DbResult&) { throw portus::DbDisconnected("private address"); });
	CHECK_THROWS_MESSAGE((verify(pool), 0), DatabaseError, "Database operation failed");
}
