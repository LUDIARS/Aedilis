#include "runtime/service_settings.hpp"

#include <string_view>

#include "runtime/cernere_origin.hpp"
#include "runtime/environment_names.hpp"
#include "runtime/listen_port.hpp"
#include "runtime/setting_path.hpp"

namespace aedilis::runtime {

namespace {

std::string trimmed_or_empty(const Environment& env, std::string_view name) {
	return std::string(env.non_blank(name).value_or(std::string_view()));
}

}

ServiceSettings resolve_service_settings(const Environment& env, const std::filesystem::path& cwd) {
	ServiceSettings settings;
	settings.port = configured_port(env.get(kEnvPort));
	settings.data_dir = resolve_setting_path(env.get(kEnvDataDir), cwd, "data");
	settings.facilities_path = resolve_setting_path(env.get(kEnvFacilities), cwd, "facilities.json");
	settings.cernere_base_url = trimmed_or_empty(env, kEnvCernereBaseUrl);
	settings.cernere_origin = cernere_origin(settings.cernere_base_url);
	settings.audience = trimmed_or_empty(env, kEnvPublicUrl);
	settings.cernere_client_id = trimmed_or_empty(env, kEnvProjectClientId);
	settings.admin_ids = parse_admin_ids(env.get(kEnvAdminIds).value_or(std::string_view()));
	if (const std::optional<std::string_view> gateway = env.non_blank(kEnvDefaultGatewayUrl)) {
		settings.default_gateway_url = std::string(*gateway);
	}
	settings.checkin_policy =
		checkin::read_checkin_policy(env.get(kEnvCheckinMinAssurance), env.get(kEnvCheckinPasskeyStreakWarn));
	return settings;
}

}
