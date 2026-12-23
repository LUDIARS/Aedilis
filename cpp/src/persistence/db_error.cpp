#include "persistence/db_error.hpp"

#include "portus/db.hpp"

namespace aedilis::persistence {

DatabaseFailure database_failure(std::string_view sqlstate) noexcept {
	if (sqlstate == "23505") return DatabaseFailure::Unique;
	if (sqlstate == "23503") return DatabaseFailure::ForeignKey;
	if (sqlstate == "23514") return DatabaseFailure::Check;
	if (sqlstate == "23502") return DatabaseFailure::NotNull;
	return DatabaseFailure::Unavailable;
}

DatabaseError::DatabaseError(std::string_view sqlstate)
	: std::runtime_error(kDatabaseErrorMessage), failure_(database_failure(sqlstate)), sqlstate_(sqlstate) {}

std::string_view DatabaseError::code() const noexcept {
	switch (failure_) {
	case DatabaseFailure::Unique: return "SQLITE_CONSTRAINT_UNIQUE";
	case DatabaseFailure::ForeignKey: return "SQLITE_CONSTRAINT_FOREIGNKEY";
	case DatabaseFailure::Check: return "SQLITE_CONSTRAINT_CHECK";
	case DatabaseFailure::NotNull: return "SQLITE_CONSTRAINT_NOTNULL";
	case DatabaseFailure::Unavailable: break;
	}
	return "DATABASE_UNAVAILABLE";
}

std::string describe(const DatabaseError& error) {
	std::string text(kDatabaseErrorMessage);
	text += " (";
	text += error.code();
	if (!error.sqlstate().empty()) {
		text += " sqlstate=";
		text += error.sqlstate();
	}
	text += ')';
	return text;
}

void rethrow_as_database_error() {
	try {
		throw;
	} catch (const DatabaseError&) {
		throw;
	} catch (const portus::DbRejected& rejected) {
		throw DatabaseError(rejected.sqlstate());
	} catch (...) {
		throw DatabaseError(std::string_view());
	}
}

}
