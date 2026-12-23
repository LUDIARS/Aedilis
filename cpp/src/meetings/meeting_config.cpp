#include "meetings/meeting_config.hpp"

#include <utility>

#include "meetings/discord_id.hpp"
#include "meetings/google_oauth_config.hpp"
#include "portus/url.hpp"
#include "runtime/environment_names.hpp"
#include "runtime/service_origin.hpp"
#include "runtime/startup_error.hpp"

namespace aedilis::meetings {

namespace {

using runtime::Environment;
using runtime::StartupError;

std::string trimmed(const Environment& env, std::string_view name) {
	return std::string(env.non_blank(name).value_or(std::string_view()));
}

// nullopt when the variable is unset. An empty value is an error, as in Node.
std::optional<bool> read_switch(const Environment& env, std::string_view name) {
	const std::optional<std::string_view> value = env.get(name);
	if (!value) return std::nullopt;
	if (*value != "true" && *value != "false") throw StartupError(std::string(name) + " must be true or false");
	return *value == "true";
}

std::optional<DiscordHandoffConfig> read_discord_handoff(const Environment& env) {
	if (!read_switch(env, runtime::kEnvDiscordHandoffEnabled).value_or(false)) return std::nullopt;
	const std::string concordia_url = trimmed(env, runtime::kEnvConcordiaUrl);
	std::string guild_id = trimmed(env, runtime::kEnvDiscordGuildId);
	if (concordia_url.empty() || !is_discord_id(guild_id)) {
		throw StartupError("Discord handoff requires CONCORDIA_URL and AEDILIS_DISCORD_GUILD_ID");
	}
	const std::optional<portus::Url> issuer = runtime::parse_service_origin(concordia_url);
	const bool is_protected =
		issuer && (issuer->scheme == "https" || (issuer->scheme == "http" && runtime::is_loopback(*issuer)));
	if (!is_protected) throw StartupError("Discord handoff issuer must be an HTTPS or loopback HTTP origin");
	return DiscordHandoffConfig{issuer->origin(), std::move(guild_id)};
}

bool read_notice_switch(const Environment& env, bool fallback) {
	const bool is_enabled = read_switch(env, runtime::kEnvDiscordEnabled).value_or(fallback);
	if (is_enabled && !env.non_blank(runtime::kEnvDiscordBotToken)) {
		throw StartupError("Discord enabled without AEDILIS_DISCORD_BOT_TOKEN");
	}
	return is_enabled;
}

portus::Url read_web_url(const std::string& text) {
	portus::Url url;
	if (!portus::parse_url(text, url) || (url.scheme != "http" && url.scheme != "https") || !url.userinfo.empty()) {
		throw StartupError("Meeting integration URLs must be HTTP(S), without credentials");
	}
	return url;
}

}

MeetingConfig read_meeting_config(const Environment& env, const MeetingDefaults& defaults) {
	MeetingConfig config;
	config.discord_handoff = read_discord_handoff(env);
	config.sends_notices = read_notice_switch(env, defaults.is_discord_enabled);
	config.cernere_public_url = trimmed(env, runtime::kEnvCernerePublicUrl);
	if (config.cernere_public_url.empty()) config.cernere_public_url = defaults.cernere_public_url;
	const portus::Url public_url = read_web_url(trimmed(env, runtime::kEnvPublicUrl));
	static_cast<void>(read_web_url(trimmed(env, runtime::kEnvCernereBaseUrl)));
	if (!config.cernere_public_url.empty()) static_cast<void>(read_web_url(config.cernere_public_url));
	config.public_origin = public_url.origin();
	config.is_https = public_url.scheme == "https";
	config.cernere_client_id = trimmed(env, runtime::kEnvProjectClientId);
	config.google_client_id = google_oauth_client_config(env).client_id;
	config.notice_interval = defaults.notice_interval;
	config.max_notice_attempts = defaults.max_notice_attempts;
	return config;
}

}
