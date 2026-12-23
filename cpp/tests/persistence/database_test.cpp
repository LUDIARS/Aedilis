// The database session: statement order, savepoints, error categories and turns (runtime.md §3.2–§3.3, §9.2–§9.3).
#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "persistence/database.hpp"
#include "persistence/db_error.hpp"
#include "persistence/serial_queue.hpp"
#include "persistence/value_codec.hpp"
#include "support/fake_database.hpp"
#include "support/test.hpp"

using namespace aedilis::persistence;
using aedilis::testing::FakePool;

namespace {

constexpr std::string_view kLock = "SELECT pg_advisory_xact_lock(17502, 2)";
constexpr std::string_view kInsert = "INSERT INTO fixture VALUES (?)";
constexpr std::string_view kInsertSent = "INSERT INTO fixture VALUES ($1)";
constexpr std::string_view kSelect = "SELECT value FROM fixture";

using Log = std::vector<std::string>;

// SELECT answers one row ('retained'); INSERT fails with `insert_sqlstate` unless it is empty.
std::shared_ptr<FakePool> fixture(std::string insert_sqlstate = {}) {
	return std::make_shared<FakePool>(
		[insert_sqlstate = std::move(insert_sqlstate)](const portus::DbQuery& query, portus::DbResult& result) {
			if (query.sql == kSelect) aedilis::testing::answer(result, {{"value", kOidText}}, {{"retained"}});
			if (query.sql == kInsertSent) {
				if (!insert_sqlstate.empty()) throw portus::DbRejected("private user data", insert_sqlstate);
				result.set_affected_rows(1);
			}
		});
}

// The DatabaseError that call throws, or a failed check.
template<class Call>
DatabaseError database_error(Call&& call) {
	try {
		call();
	} catch (const DatabaseError& error) {
		return error;
	}
	aedilis::testing::report_failure(__FILE__, __LINE__, "no DatabaseError");
	return DatabaseError("");
}

}

AEDILIS_TEST(a_read_outside_a_transaction_takes_no_lock) {
	const auto pool = fixture();
	Database database(pool);
	const auto row = database.get(kSelect);
	CHECK(row && row->text("value") == "retained");
	CHECK(pool->log() == Log({"ACQUIRE", std::string(kSelect), "RELEASE"}));
}

AEDILIS_TEST(a_write_outside_a_transaction_gets_its_own) {
	const auto pool = fixture();
	Database database(pool);
	CHECK(database.run(kInsert, {"first"}) == 1);
	CHECK(pool->log() == Log({"ACQUIRE", "BEGIN", std::string(kLock), "SAVEPOINT aedilis_statement_0",
		std::string(kInsertSent), "RELEASE SAVEPOINT aedilis_statement_0", "COMMIT", "RELEASE"}));
}

AEDILIS_TEST(a_transaction_uses_one_connection_and_one_savepoint_counter) {
	const auto pool = fixture();
	Database database(pool);
	const std::string value = database.transact([](SqlSession& session) {
		session.run(kInsert, {"first"});
		session.transact([](SqlSession& nested) { nested.run(kInsert, {"second"}); });
		return session.get(kSelect)->text("value");
	});
	CHECK(value == "retained");
	CHECK(pool->log() == Log({"ACQUIRE", "BEGIN", std::string(kLock), "SAVEPOINT aedilis_statement_0",
		std::string(kInsertSent), "RELEASE SAVEPOINT aedilis_statement_0", "SAVEPOINT aedilis_nested_1",
		"SAVEPOINT aedilis_statement_2", std::string(kInsertSent), "RELEASE SAVEPOINT aedilis_statement_2",
		"RELEASE SAVEPOINT aedilis_nested_1", "SAVEPOINT aedilis_statement_3", std::string(kSelect),
		"RELEASE SAVEPOINT aedilis_statement_3", "COMMIT", "RELEASE"}));
}

AEDILIS_TEST(a_handled_constraint_violation_leaves_the_transaction_usable) {
	const auto pool = fixture("23505");
	Database database(pool);
	database.transact([](SqlSession& session) {
		const DatabaseError error = database_error([&session] { session.run(kInsert, {"first"}); });
		CHECK(error.failure() == DatabaseFailure::Unique);
		CHECK(error.code() == "SQLITE_CONSTRAINT_UNIQUE");
		CHECK(std::string_view(error.what()) == "Database operation failed");
		CHECK(describe(error) == "Database operation failed (SQLITE_CONSTRAINT_UNIQUE sqlstate=23505)");
		CHECK(session.get(kSelect)->text("value") == "retained");
	});
	const Log log = pool->log();
	CHECK(std::ranges::contains(log, "ROLLBACK TO SAVEPOINT aedilis_statement_0"));
	CHECK(std::ranges::contains(log, "COMMIT"));
	CHECK(!std::ranges::contains(log, "ROLLBACK"));
}

AEDILIS_TEST(an_exception_of_the_work_rolls_back_and_stays_unchanged) {
	const auto pool = fixture();
	Database database(pool);
	const auto reject = [](SqlSession& session) {
		session.run(kInsert, {"first"});
		throw std::domain_error("domain rejection");
	};
	CHECK_THROWS_MESSAGE((database.transact(reject), 0), std::domain_error, "domain rejection");
	const Log log = pool->log();
	CHECK(log.size() >= 2 && log[log.size() - 2] == "ROLLBACK" && log.back() == "RELEASE");
	CHECK(!std::ranges::contains(log, "COMMIT"));
}

AEDILIS_TEST(an_exception_of_nested_work_undoes_only_the_nested_part) {
	const auto pool = fixture();
	Database database(pool);
	database.transact([](SqlSession& session) {
		session.run(kInsert, {"outer"});
		const auto reject = [](SqlSession& nested) {
			nested.run(kInsert, {"nested"});
			throw std::domain_error("nested rejection");
		};
		CHECK_THROWS_MESSAGE((session.transact(reject), 0), std::domain_error, "nested rejection");
	});
	const Log log = pool->log();
	CHECK(std::ranges::contains(log, "ROLLBACK TO SAVEPOINT aedilis_nested_1"));
	CHECK(std::ranges::contains(log, "COMMIT"));
}

AEDILIS_TEST(a_foreign_key_violation_at_commit_is_categorised) {
	const auto pool = std::make_shared<FakePool>([](const portus::DbQuery& query, portus::DbResult&) {
		if (query.sql == "COMMIT") throw portus::DbRejected("private user data", "23503");
	});
	Database database(pool);
	const DatabaseError error = database_error([&database] { database.run(kInsert, {"first"}); });
	CHECK(error.code() == "SQLITE_CONSTRAINT_FOREIGNKEY");
	CHECK(error.is_constraint_violation());
}

AEDILIS_TEST(every_other_failure_is_unavailable_without_details) {
	const auto pool = std::make_shared<FakePool>(
		[](const portus::DbQuery&, portus::DbResult&) { throw portus::DbTimeout("private detail"); });
	Database database(pool);
	const DatabaseError timeout = database_error([&database] { static_cast<void>(database.all(kSelect)); });
	CHECK(timeout.code() == "DATABASE_UNAVAILABLE");
	CHECK(!timeout.is_constraint_violation());
	CHECK(describe(timeout) == "Database operation failed (DATABASE_UNAVAILABLE)");
	// Failures before the driver is reached look the same.
	const DatabaseError literal = database_error([&database] { static_cast<void>(database.all("SELECT '")); });
	CHECK(literal.code() == "DATABASE_UNAVAILABLE");
}

// libpq would send only the text before the NUL.
AEDILIS_TEST(text_with_a_nul_character_is_not_sent) {
	const auto pool = fixture();
	Database database(pool);
	const DatabaseError error =
		database_error([&database] { database.run(kInsert, {std::string("cut\0here", 8)}); });
	CHECK(error.code() == "DATABASE_UNAVAILABLE");
	CHECK(!std::ranges::contains(pool->log(), kInsertSent));
}

AEDILIS_TEST(the_outer_session_inside_a_transaction_is_refused) {
	Database database(fixture());
	database.transact([&database](SqlSession&) {
		CHECK_THROWS_MESSAGE(database.all(kSelect), std::logic_error,
			"database operation started inside another one; use the transaction's session");
	});
	CHECK(database.get(kSelect).has_value());
}

AEDILIS_TEST(an_unrelated_read_waits_for_the_running_transaction) {
	const auto pool = fixture();
	Database database(pool);
	std::thread reader;
	database.transact([&database, &reader](SqlSession& session) {
		reader = std::thread([&database] { static_cast<void>(database.all(kSelect)); });
		session.run(kInsert, {"first"});
	});
	reader.join();
	const Log log = pool->log();
	const auto commit = std::ranges::find(log, "COMMIT");
	const auto select = std::ranges::find(log, kSelect);
	CHECK(commit != log.end() && select != log.end() && commit < select);
}

AEDILIS_TEST(turns_start_in_the_order_of_arrival) {
	constexpr int waiters = 8;
	SerialQueue queue;
	std::vector<int> order;	// written only by the holder of a turn
	std::vector<std::thread> threads;
	{
		const SerialQueue::Turn first(queue);
		for (int i = 0; i < waiters; ++i) {
			threads.emplace_back([&queue, &order, i] {
				const SerialQueue::Turn turn(queue);
				order.push_back(i);
			});
			while (queue.waiting() != static_cast<std::uint64_t>(i) + 1) std::this_thread::yield();
		}
	}
	for (std::thread& thread : threads) thread.join();
	CHECK(order.size() == waiters && std::ranges::is_sorted(order));
}
