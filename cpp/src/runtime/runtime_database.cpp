#include "runtime/runtime_database.hpp"

#include <chrono>
#include <string>

#include "persistence/database.hpp"
#include "persistence/database_limits.hpp"
#include "persistence/postgres_verify.hpp"
#include "runtime/database_url.hpp"

namespace aedilis::runtime {

namespace {

std::shared_ptr<portus::PostgresPool> open_pool(std::string_view url) {
	require_approved_database_url(url);
	return std::make_shared<portus::PostgresPool>(std::string(url), service_postgres_policy());
}

}

portus::PostgresPolicy service_postgres_policy() {
	portus::PostgresPolicy policy{};
	policy.capacity = persistence::kPoolCapacity;
	policy.acquire_timeout = persistence::kAcquireTimeout;
	policy.statement_timeout = persistence::kStatementTimeout;
	policy.keepalive_idle = std::chrono::seconds(0);	// Node's pg leaves TCP keepalive off
	policy.idle_timeout = persistence::kIdleTimeout;
	policy.connect_timeout = persistence::kAcquireTimeout;
	policy.application_name = std::string(persistence::kApplicationName);
	return policy;
}

RuntimeDatabase::RuntimeDatabase(std::string_view url)
	: pool_(open_pool(url)), session_(std::make_shared<persistence::Database>(pool_)) {
	persistence::verify_postgres(*session_);
}

bool RuntimeDatabase::close() {
	return pool_->close(std::chrono::steady_clock::now() + persistence::kCloseTimeout);
}

}
