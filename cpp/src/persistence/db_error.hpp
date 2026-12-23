#pragma once
// What the domain code may know about a failed database operation (runtime.md §3.3): a category and the SQLSTATE.
// PostgreSQL's message, detail, values and SQL never leave the persistence layer.
#include <stdexcept>
#include <string>
#include <string_view>

namespace aedilis::persistence {

inline constexpr const char* kDatabaseErrorMessage = "Database operation failed";

enum class DatabaseFailure {
	Unavailable,	// anything that is not one of the constraints below, including timeouts and lost connections
	Unique,
	ForeignKey,
	Check,
	NotNull,
};

// The category of a SQLSTATE: 23505, 23503, 23514, 23502; Unavailable for any other text.
[[nodiscard]] DatabaseFailure database_failure(std::string_view sqlstate) noexcept;

class DatabaseError : public std::runtime_error {
public:
	// sqlstate is the server's five-character code, or empty when there is none.
	explicit DatabaseError(std::string_view sqlstate);

	[[nodiscard]] DatabaseFailure failure() const noexcept { return failure_; }
	// Node's error code for the category: "SQLITE_CONSTRAINT_UNIQUE", …, "DATABASE_UNAVAILABLE".
	[[nodiscard]] std::string_view code() const noexcept;
	[[nodiscard]] std::string_view sqlstate() const noexcept { return sqlstate_; }
	// code().startsWith('SQLITE_CONSTRAINT') in Node.
	[[nodiscard]] bool is_constraint_violation() const noexcept { return failure_ != DatabaseFailure::Unavailable; }

private:
	DatabaseFailure failure_;
	std::string sqlstate_;
};

// "Database operation failed (DATABASE_UNAVAILABLE sqlstate=42P01)", for logs.
[[nodiscard]] std::string describe(const DatabaseError& error);

// Rethrow the current exception as a DatabaseError; a DatabaseError is rethrown unchanged.
// Must be called inside a catch block.
[[noreturn]] void rethrow_as_database_error();

}
