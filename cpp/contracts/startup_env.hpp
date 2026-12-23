#pragma once
// C-1 predicates (the C++ twin of contracts/startup-env.contract.ts).
// The criterion is the same as the TypeScript registry entry; the C++ and Node services never run in production
// at the same time, so the shared ID does not mix observations.
#include <array>
#include <string>
#include <string_view>

#include "augur/contract_runtime.hpp"
#include "runtime/environment.hpp"

namespace aedilis::contracts {

namespace detail {

inline constexpr std::array<std::string_view, 4> kStartupEnvRequired = {
	"CERNERE_BASE_URL",
	"AEDILIS_PUBLIC_URL",
	"CERNERE_PROJECT_CLIENT_ID",
	"CERNERE_PROJECT_CLIENT_SECRET",
};

// The expected diagnostic for env, or an empty string when nothing is missing.
inline std::string startup_env_expected_failure(const runtime::Environment& env) {
	std::string names;
	for (const std::string_view key : kStartupEnvRequired) {
		if (env.non_blank(key)) continue;
		if (!names.empty()) names += ", ";
		names += key;
	}
	return names.empty() ? std::string() : "[bootstrap] Missing required environment: " + names;
}

}

// post(_, env): assert_required_env returned, so all four variables are non-blank.
inline bool startup_env_post(const runtime::Environment& env) {
	return detail::startup_env_expected_failure(env).empty();
}

// postThrow(error, env): something is missing and the message is exactly the names-only diagnostic.
// The Augur C++ runtime does not observe calls that throw, so CTest evaluates this predicate.
inline bool startup_env_post_throw(std::string_view message, const runtime::Environment& env) {
	const std::string expected = detail::startup_env_expected_failure(env);
	return !expected.empty() && message == expected;
}

inline const auto startup_env = augur::post_only([](const runtime::Environment& env) { return startup_env_post(env); });

}
