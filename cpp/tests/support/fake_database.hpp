#pragma once
// A DbPool whose connections run a function instead of PostgreSQL. No database is contacted.
#include <functional>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "portus/db.hpp"

namespace aedilis::testing {

// Receives every statement, including SAVEPOINT and the advisory lock. Answers with rows (see answer) or throws
// what the driver would throw; a handler that does nothing is a statement without rows.
using FakeStatement = std::function<void(const portus::DbQuery& query, portus::DbResult& result)>;

// Columns and rows of one answer. The row description is written only when the caller asks for it, as libpq does.
inline void answer(portus::DbResult& result, std::initializer_list<portus::DbColumnView> columns,
	std::initializer_list<std::vector<portus::DbText>> rows) {
	if (result.wants_metadata()) result.describe(columns);
	for (const std::vector<portus::DbText>& row : rows) result.append(row);
	result.set_affected_rows(rows.size());
}

// What the pool and its connections did, in order: "ACQUIRE", "BEGIN", each SQL text, "COMMIT", "ROLLBACK",
// "RELEASE". Thread-safety: thread-safe.
class FakeLog {
public:
	void add(std::string_view entry) {
		const std::scoped_lock lock(mutex_);
		entries_.emplace_back(entry);
	}
	[[nodiscard]] std::vector<std::string> entries() const {
		const std::scoped_lock lock(mutex_);
		return entries_;
	}

private:
	mutable std::mutex mutex_;
	std::vector<std::string> entries_;
};

class FakeConnection final : public portus::DbConnection {
public:
	FakeConnection(std::shared_ptr<FakeLog> log, FakeStatement statement)
		: log_(std::move(log)), statement_(std::move(statement)) {
		log_->add("ACQUIRE");
	}
	~FakeConnection() override { log_->add("RELEASE"); }
	FakeConnection(const FakeConnection&) = delete;
	FakeConnection& operator=(const FakeConnection&) = delete;

	void begin(portus::DbDeadline) override { log_->add("BEGIN"); }
	// Goes through the handler as a statement, so a test can fail it (deferred foreign keys).
	void commit(portus::DbDeadline deadline) override { static_cast<void>(query({"COMMIT", {}, 0}, deadline)); }
	void rollback(portus::DbDeadline) override { log_->add("ROLLBACK"); }

private:
	void execute(const portus::DbQuery& request, portus::DbDeadline, portus::DbResult& result) override {
		log_->add(request.sql);
		if (statement_) statement_(request, result);
	}

	std::shared_ptr<FakeLog> log_;
	FakeStatement statement_;
};

class FakePool final : public portus::DbPool {
public:
	explicit FakePool(FakeStatement statement = {})
		: log_(std::make_shared<FakeLog>()), statement_(std::move(statement)) {}

	std::unique_ptr<portus::DbConnection> acquire(portus::DbDeadline) override {
		return std::make_unique<FakeConnection>(log_, statement_);
	}

	[[nodiscard]] std::vector<std::string> log() const { return log_->entries(); }

private:
	std::shared_ptr<FakeLog> log_;
	FakeStatement statement_;
};

}
