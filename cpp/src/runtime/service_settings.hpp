#pragma once
// Settings resolved from the environment at startup (runtime.md §2.1 step 3, §6.1). Pure: no I/O.
#include <filesystem>
#include <optional>
#include <string>

#include "checkin/checkin_policy.hpp"
#include "runtime/admin_ids.hpp"
#include "runtime/environment.hpp"

namespace aedilis::runtime {

// No secret is held here: CERNERE_PROJECT_CLIENT_SECRET, AEDILIS_DATABASE_URL, GLAB_AEDILIS_CONTEXT_SECRET and
// MEMORIA_WEBHOOK_URL stay in the Environment snapshot and are read by the areas that use them.
struct ServiceSettings {
	int port = 17502;							// configured value; /api/health echoes it, not the bound port
	std::filesystem::path data_dir;				// absolute; only printed in the startup banner
	std::filesystem::path facilities_path;		// absolute
	std::string cernere_base_url;				// trimmed; only printed in the startup banner
	std::string cernere_origin;					// where Cernere is called, without a trailing slash
	std::string audience;						// AEDILIS_PUBLIC_URL, trimmed
	std::string cernere_client_id;				// trimmed; an identifier, not a secret (printed at startup)
	AdminIds admin_ids;
	std::optional<std::string> default_gateway_url;	// trimmed; nullopt when unset or blank
	checkin::CheckinPolicy checkin_policy;
};

// Call after assert_required_env succeeded (the required values are then non-blank).
// Throws StartupError for an invalid AEDILIS_PORT, an unusable CERNERE_BASE_URL or too many AEDILIS_ADMIN_IDS
// entries.
[[nodiscard]] ServiceSettings resolve_service_settings(const Environment& env, const std::filesystem::path& cwd);

}
