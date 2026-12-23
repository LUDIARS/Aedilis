// Reproduces test/env-bootstrap.test.ts (contract C-1) and fixes the C++ decision on AEDILIS_DB_BACKEND.
#include "runtime/env_bootstrap.hpp"

#include <array>
#include <optional>
#include <string>

#include "../contracts/startup_env.hpp"
#include "runtime/startup_error.hpp"
#include "support/test.hpp"

namespace {

using aedilis::runtime::Environment;
using aedilis::runtime::StartupError;

const Environment::Entries kComplete = {
	{"CERNERE_BASE_URL", "https://cernere.example"},
	{"AEDILIS_PUBLIC_URL", "https://aedilis.example"},
	{"CERNERE_PROJECT_CLIENT_ID", "test-client"},
	{"CERNERE_PROJECT_CLIENT_SECRET", "test-secret"},
};

Environment with(Environment::Entries entries, const std::string& name, const std::string& value) {
	entries.insert_or_assign(name, value);
	return Environment(std::move(entries));
}

Environment without(Environment::Entries entries, const std::string& name) {
	entries.erase(name);
	return Environment(std::move(entries));
}

}

AEDILIS_TEST(required_env_accepts_the_four_variables_without_admin_ids) {
	const Environment env(kComplete);
	aedilis::runtime::assert_required_env(env);
	CHECK(aedilis::contracts::startup_env_post(env));
	CHECK(env == Environment(kComplete));
}

AEDILIS_TEST(required_env_rejects_each_missing_or_blank_variable) {
	for (const std::string_view key : aedilis::runtime::kRequiredEnvironment) {
		const std::string name(key);
		const std::string message = "[bootstrap] Missing required environment: " + name;
		const std::array<Environment, 3> environments = {
			without(kComplete, name), with(kComplete, name, ""), with(kComplete, name, " \t\n")};
		for (const Environment& env : environments) {
			CHECK_THROWS_MESSAGE(aedilis::runtime::assert_required_env(env), StartupError, message);
			CHECK(aedilis::contracts::startup_env_post_throw(message, env));
		}
	}
}

AEDILIS_TEST(required_env_lists_every_missing_name_and_no_value) {
	const Environment env({{"CERNERE_PROJECT_CLIENT_SECRET", "private-test-value"}});
	CHECK_THROWS_MESSAGE(aedilis::runtime::assert_required_env(env), StartupError,
		"[bootstrap] Missing required environment: CERNERE_BASE_URL, AEDILIS_PUBLIC_URL, CERNERE_PROJECT_CLIENT_ID");
}

AEDILIS_TEST(required_env_does_not_accept_legacy_credentials) {
	const Environment env({{"INFISICAL_CLIENT_ID", "legacy"}, {"INFISICAL_CLIENT_SECRET", "legacy"}});
	CHECK_THROWS_MESSAGE(aedilis::runtime::assert_required_env(env), StartupError,
		"[bootstrap] Missing required environment: CERNERE_BASE_URL, AEDILIS_PUBLIC_URL, CERNERE_PROJECT_CLIENT_ID, "
		"CERNERE_PROJECT_CLIENT_SECRET");
}

AEDILIS_TEST(startup_env_contract_rejects_wrong_success_and_failure) {
	const Environment empty;
	const Environment complete(kComplete);
	CHECK(!aedilis::contracts::startup_env_post(empty));
	CHECK(!aedilis::contracts::startup_env_post_throw("unexpected failure", complete));
	CHECK(!aedilis::contracts::startup_env_post_throw("private-test-value", empty));
}

AEDILIS_TEST(database_env_requires_postgres_and_its_url) {
	using aedilis::runtime::assert_database_env;
	constexpr std::string_view unsupported = "[bootstrap] Unsupported AEDILIS_DB_BACKEND";
	// Unset is Node's "sqlite", which the C++ service does not have.
	CHECK_THROWS_MESSAGE(assert_database_env(Environment()), StartupError, unsupported);
	for (const std::string backend : {"", "  ", "sqlite", "invalid", "Postgres"}) {
		CHECK_THROWS_MESSAGE(assert_database_env(Environment({{"AEDILIS_DB_BACKEND", backend}})), StartupError,
			unsupported);
	}
	constexpr std::string_view missing_url = "[bootstrap] Missing required environment: AEDILIS_DATABASE_URL";
	CHECK_THROWS_MESSAGE(assert_database_env(Environment({{"AEDILIS_DB_BACKEND", "postgres"}})), StartupError,
		missing_url);
	CHECK_THROWS_MESSAGE(assert_database_env(Environment({{"AEDILIS_DB_BACKEND", "postgres"},
							 {"AEDILIS_DATABASE_URL", " "}})), StartupError, missing_url);
	assert_database_env(Environment({{"AEDILIS_DB_BACKEND", " postgres "}, {"AEDILIS_DATABASE_URL", "set"}}));
}
