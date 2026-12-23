#pragma once
// Startup environment checks (runtime.md §7.1). Both run before any database, HTTP or outbound work.
#include <array>
#include <span>
#include <string>
#include <string_view>

#include "runtime/environment.hpp"
#include "runtime/environment_names.hpp"

namespace aedilis::runtime {

// The four variables C-1 requires, in the order the diagnostic lists them.
inline constexpr std::array<std::string_view, 4> kRequiredEnvironment = {
	kEnvCernereBaseUrl,
	kEnvPublicUrl,
	kEnvProjectClientId,
	kEnvProjectClientSecret,
};

inline constexpr std::string_view kMissingEnvironmentPrefix = "[bootstrap] Missing required environment: ";
inline constexpr std::string_view kUnsupportedBackendMessage = "[bootstrap] Unsupported AEDILIS_DB_BACKEND";

// "[bootstrap] Missing required environment: " followed by the names joined with ", ".
[[nodiscard]] std::string missing_environment_message(std::span<const std::string_view> names);

// C-1 assertRequiredEnv: succeed when the four required variables are non-blank after an ECMAScript trim;
// otherwise throw StartupError naming every missing variable (never a value). AEDILIS_ADMIN_IDS is optional.
// The environment is only read.
void assert_required_env(const Environment& env);

// runtime.md §7.1 steps 3–4 (C++ decision): the C++ service is PostgreSQL only. A backend other than
// "postgres" after trim, including unset (Node's default "sqlite"), throws StartupError
// "[bootstrap] Unsupported AEDILIS_DB_BACKEND"; a blank AEDILIS_DATABASE_URL throws
// "[bootstrap] Missing required environment: AEDILIS_DATABASE_URL". Not part of C-1.
void assert_database_env(const Environment& env);

}
