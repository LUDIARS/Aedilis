#include "runtime/env_bootstrap.hpp"

#include <string>
#include <vector>

#include "runtime/startup_error.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:cce2afac */
#include "../../contracts/startup_env.hpp" /* augur-inject:contract-predicate:bbaf56c7 */

namespace aedilis::runtime {

namespace {

constexpr std::string_view kPostgresBackend = "postgres";
constexpr std::string_view kNodeDefaultBackend = "sqlite";

}

std::string missing_environment_message(std::span<const std::string_view> names) {
	std::string message(kMissingEnvironmentPrefix);
	for (std::size_t i = 0; i < names.size(); ++i) {
		if (i > 0) message += ", ";
		message += names[i];
	}
	return message;
}

void assert_required_env(const Environment& env) { return ::augur::invoke_observed(::augur::ContractSpec{"C-1", "44d63169", "src/runtime/env_bootstrap.cpp:26"}, aedilis::contracts::startup_env, [&]() -> void { /* augur-inject:contract-wrap:44d63169 */
	std::vector<std::string_view> missing;
	for (const std::string_view key : kRequiredEnvironment) {
		if (!env.non_blank(key)) missing.push_back(key);
	}
	// Only allow-listed names belong in diagnostics; never include env values.
	if (!missing.empty()) throw StartupError(missing_environment_message(missing));
}, env); /* augur-inject:contract-end:44d63169 */ }

void assert_database_env(const Environment& env) {
	const std::string_view backend = env.non_blank(kEnvDatabaseBackend).value_or(kNodeDefaultBackend);
	if (backend != kPostgresBackend) throw StartupError(std::string(kUnsupportedBackendMessage));
	if (!env.non_blank(kEnvDatabaseUrl)) {
		const std::string_view name = kEnvDatabaseUrl;
		throw StartupError(missing_environment_message(std::span<const std::string_view>(&name, 1)));
	}
}

}
