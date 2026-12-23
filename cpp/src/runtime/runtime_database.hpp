#pragma once
// The service's PostgreSQL connection from startup check to close (openRuntimeDatabase, runtime.md §3.5).
#include <memory>
#include <string_view>

#include "persistence/sql_session.hpp"
#include "portus/postgres.hpp"

namespace aedilis::runtime {

// Node's pool policy (runtime.md §3.4).
[[nodiscard]] portus::PostgresPolicy service_postgres_policy();

// Thread-safety: session() may be used from any worker thread; the other members belong to the main thread.
class RuntimeDatabase {
public:
	// Check the URL, connect, and run verify_postgres. Nothing is contacted when the URL is refused.
	// Throws StartupError, persistence::DatabaseNotApproved or persistence::DatabaseError; the messages carry no
	// part of the URL.
	explicit RuntimeDatabase(std::string_view url);

	[[nodiscard]] const std::shared_ptr<persistence::SqlSession>& session() const noexcept { return session_; }

	// Call after the HTTP server and every background job have stopped. False when a leased session did not
	// return within kCloseTimeout.
	[[nodiscard]] bool close();

private:
	std::shared_ptr<portus::PostgresPool> pool_;
	std::shared_ptr<persistence::SqlSession> session_;
};

}
