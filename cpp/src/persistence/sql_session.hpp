#pragma once
// The only way domain code reaches the database (runtime.md §3.1): Node's prepare(db, sql).all/get/run and
// transaction(db, work). Functions take a SqlSession& and work both outside and inside a transaction. Inside one
// they must use the session that transact passes to the work, not the outer one.
#include <cstdint>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "persistence/row.hpp"
#include "persistence/sql_value.hpp"

namespace aedilis::persistence {

// SQL is written with `?` placeholders, as in Node. Every database failure is thrown as DatabaseError.
class SqlSession {
public:
	virtual ~SqlSession() = default;

	// Every row, at most kMaxRows; more rows are a DatabaseError.
	[[nodiscard]] virtual std::vector<Row> all(std::string_view sql, const SqlValues& values = {}) = 0;
	// The first row of all(). The statement's own LIMIT decides how many rows are read.
	[[nodiscard]] std::optional<Row> get(std::string_view sql, const SqlValues& values = {});
	// The number of changed rows. Outside a transaction the statement gets its own, so every write holds the
	// advisory lock.
	virtual std::uint64_t run(std::string_view sql, const SqlValues& values = {}) = 0;

	// Run work(session) in a transaction, or in a savepoint when this session is already in one. Returns what
	// work returns. An exception from work undoes its changes and is rethrown unchanged.
	template<class Work>
	auto transact(Work&& work) {
		using Result = std::invoke_result_t<Work&, SqlSession&>;
		if constexpr (std::is_void_v<Result>) {
			run_transaction([&work](SqlSession& session) { work(session); });
		} else {
			std::optional<Result> result;
			run_transaction([&work, &result](SqlSession& session) { result.emplace(work(session)); });
			// A run_transaction that returns without running the work leaves no result to return.
			if (!result) throw std::logic_error("transaction ended without running its work");
			return std::move(*result);
		}
	}

private:
	virtual void run_transaction(const std::function<void(SqlSession&)>& work) = 0;
};

}
