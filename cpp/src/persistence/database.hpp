#pragma once
// The service's database: one operation at a time over the connection pool (runtime.md §3.2).
#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>
#include <vector>

#include "persistence/serial_queue.hpp"
#include "persistence/sql_session.hpp"
#include "portus/db.hpp"

namespace aedilis::persistence {

// Statements outside a transaction and whole transactions run in the order of arrival, one at a time.
//   all:      one statement on any pooled connection, no BEGIN and no advisory lock
//   run:      a transaction with that one statement
//   transact: BEGIN, SELECT pg_advisory_xact_lock(17502, 2), work, COMMIT
// Inside a transaction each statement has a savepoint, so a constraint violation the work handles leaves the
// transaction usable. Foreign keys are deferred: their violations are thrown at COMMIT.
// Thread-safety: thread-safe. Calls block; use worker threads only.
class Database final : public SqlSession {
public:
	explicit Database(std::shared_ptr<portus::DbPool> pool);

	[[nodiscard]] std::vector<Row> all(std::string_view sql, const SqlValues& values = {}) override;
	std::uint64_t run(std::string_view sql, const SqlValues& values = {}) override;

private:
	void run_transaction(const std::function<void(SqlSession&)>& work) override;

	std::shared_ptr<portus::DbPool> pool_;
	SerialQueue operations_;
};

}
