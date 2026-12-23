#pragma once
// The startup check of the database (verifyPostgres of server/lib/database-bootstrap.ts, runtime.md §3.5).
#include <stdexcept>

#include "persistence/sql_session.hpp"

namespace aedilis::persistence {

inline constexpr const char* kWrongTargetMessage =
	"Ae PostgreSQL database or role does not match the approved target";
inline constexpr const char* kIncompleteSchemaMessage =
	"Ae PostgreSQL schema is incomplete; apply the approved service migration before starting";
inline constexpr const char* kMissingReceiptMessage = "Ae PostgreSQL data transfer receipt is missing";

// The database answered, but it is not one the service may use. what() is one of the messages above.
class DatabaseNotApproved : public std::runtime_error {
public:
	using std::runtime_error::runtime_error;
};

// Check the database and role names, create meeting_glab_handoff if it is missing (the only DDL the service runs),
// check that every column of service_schema() exists, and check the data transfer receipt. An empty database is
// refused, never filled. Throws DatabaseNotApproved or DatabaseError.
void verify_postgres(SqlSession& database);

}
