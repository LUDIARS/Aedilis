#include "persistence/database.hpp"

#include <chrono>
#include <stdexcept>
#include <string>
#include <utility>

#include "persistence/database_limits.hpp"
#include "persistence/db_error.hpp"
#include "persistence/sql_parameters.hpp"
#include "persistence/value_codec.hpp"
#include "portus/postgres_transaction.hpp"

namespace aedilis::persistence {

namespace {

using SessionWork = std::function<void(SqlSession&)>;

portus::DbDeadline after(std::chrono::milliseconds limit) {
	return std::chrono::steady_clock::now() + limit;
}

// A statement in the driver's form. values must outlive it.
class BoundStatement {
public:
	BoundStatement(std::string_view sql, const SqlValues& values) : sql_(postgres_parameters(sql)) {
		parameters_.reserve(values.size());
		for (const SqlValue& value : values) {
			const portus::DbText text = value.view();
			// PostgreSQL text cannot hold NUL, and libpq would silently cut the value there.
			if (text && text->contains('\0')) throw std::invalid_argument("SQL text holds a NUL character");
			parameters_.push_back(text);
		}
	}

	[[nodiscard]] portus::DbQuery query() const { return {sql_, parameters_, kMaxRows}; }

private:
	std::string sql_;
	std::vector<portus::DbText> parameters_;
};

portus::PostgresTransactionOptions transaction_options() {
	portus::PostgresTransactionOptions options;
	options.advisory_lock = portus::PostgresAdvisoryLock{kAdvisoryLockKey1, kAdvisoryLockKey2};
	options.statement_savepoint_prefix = "aedilis_statement_";
	options.nested_savepoint_prefix = "aedilis_nested_";
	return options;
}

// Calls open(guarded), which calls guarded once between BEGIN and COMMIT (or SAVEPOINT and RELEASE). What the
// work itself throws leaves unchanged; a failure of the surrounding commands becomes a DatabaseError.
template<class Open>
void keep_work_exceptions(const SessionWork& work, Open&& open) {
	bool in_work = false;
	try {
		open([&work, &in_work](SqlSession& session) {
			in_work = true;
			work(session);
			in_work = false;
		});
	} catch (...) {
		if (in_work) throw;
		rethrow_as_database_error();
	}
}

class TransactionSession final : public SqlSession {
public:
	explicit TransactionSession(portus::PostgresTransaction& transaction) : transaction_(transaction) {}

	[[nodiscard]] std::vector<Row> all(std::string_view sql, const SqlValues& values) override {
		try {
			return decode_rows(statement(sql, values));
		} catch (...) {
			rethrow_as_database_error();
		}
	}

	std::uint64_t run(std::string_view sql, const SqlValues& values) override {
		try {
			return statement(sql, values).affected_rows;
		} catch (...) {
			rethrow_as_database_error();
		}
	}

private:
	portus::DbCommandResult statement(std::string_view sql, const SqlValues& values) {
		const BoundStatement bound(sql, values);
		return transaction_.statement(bound.query());
	}

	void run_transaction(const SessionWork& work) override {
		keep_work_exceptions(work, [this](const auto& guarded) {
			transaction_.nested([this, &guarded](portus::PostgresTransaction&) { guarded(*this); });
		});
	}

	portus::PostgresTransaction& transaction_;
};

}

Database::Database(std::shared_ptr<portus::DbPool> pool) : pool_(std::move(pool)) {
	if (pool_ == nullptr) throw std::invalid_argument("database pool is missing");
}

std::vector<Row> Database::all(std::string_view sql, const SqlValues& values) {
	const SerialQueue::Turn turn(operations_);
	try {
		const BoundStatement bound(sql, values);
		const std::unique_ptr<portus::DbConnection> lease = pool_->acquire(after(kAcquireTimeout));
		return decode_rows(lease->command(bound.query(), after(kStatementTimeout)));
	} catch (...) {
		rethrow_as_database_error();
	}
}

std::uint64_t Database::run(std::string_view sql, const SqlValues& values) {
	return transact([sql, &values](SqlSession& session) { return session.run(sql, values); });
}

void Database::run_transaction(const SessionWork& work) {
	const SerialQueue::Turn turn(operations_);
	keep_work_exceptions(work, [this](const auto& guarded) {
		const std::unique_ptr<portus::DbConnection> lease = pool_->acquire(after(kAcquireTimeout));
		portus::run_postgres_transaction(*lease, after(kTransactionTimeout), transaction_options(),
			[&guarded](portus::PostgresTransaction& transaction) {
				TransactionSession session(transaction);
				guarded(session);
			});
	});
}

}
