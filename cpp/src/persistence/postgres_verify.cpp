#include "persistence/postgres_verify.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "persistence/schema_reference.hpp"

namespace aedilis::persistence {

namespace {

constexpr std::string_view kTargetSql = "SELECT current_database() AS database, current_user AS role";
constexpr std::string_view kApprovedDatabase = "aedilis";
constexpr std::string_view kApprovedRole = "aedilis_app";

constexpr std::string_view kGlabHandoffSchemaSql =
	"CREATE TABLE IF NOT EXISTS meeting_glab_handoff (\n"
	"  meeting_id TEXT PRIMARY KEY REFERENCES meeting_poll(id), snapshot_json TEXT NOT NULL\n"
	")";

constexpr std::string_view kColumnsSql =
	"SELECT table_name,column_name,udt_name FROM information_schema.columns WHERE table_schema='public'";

constexpr std::string_view kReceiptSql = "SELECT artifact_sha256 FROM aedilis_transfer_receipt LIMIT 1";
constexpr std::size_t kSha256HexLength = 64;

void require_approved_target(SqlSession& database) {
	const std::optional<Row> target = database.get(kTargetSql);
	if (!target || target->optional_text("database") != kApprovedDatabase
		|| target->optional_text("role") != kApprovedRole) {
		throw DatabaseNotApproved(kWrongTargetMessage);
	}
}

void require_service_schema(SqlSession& database) {
	const std::vector<Row> actual = database.all(kColumnsSql);
	const auto exists = [&actual](const SchemaColumn& needed) {
		return std::ranges::any_of(actual, [&needed](const Row& row) {
			return row.optional_text("table_name") == needed.table && row.optional_text("column_name") == needed.column
				&& row.optional_text("udt_name") == needed.udt;
		});
	};
	if (!std::ranges::all_of(service_schema(), exists)) throw DatabaseNotApproved(kIncompleteSchemaMessage);
}

bool is_sha256_hex(std::string_view text) {
	return text.size() == kSha256HexLength
		&& std::ranges::all_of(text, [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

void require_transfer_receipt(SqlSession& database) {
	const std::optional<Row> receipt = database.get(kReceiptSql);
	if (!receipt || !is_sha256_hex(receipt->optional_text("artifact_sha256").value_or(std::string()))) {
		throw DatabaseNotApproved(kMissingReceiptMessage);
	}
}

}

void verify_postgres(SqlSession& database) {
	require_approved_target(database);
	database.run(kGlabHandoffSchemaSql);
	require_service_schema(database);
	require_transfer_receipt(database);
}

}
