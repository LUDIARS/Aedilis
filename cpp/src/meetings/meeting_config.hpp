#pragma once
// The meeting settings resolved at startup (config.ts; meetings-session.md §6). No secret is held here: the Discord
// bot token stays in the Environment snapshot until the notice delivery takes it.
#include <chrono>
#include <optional>
#include <string>
#include <string_view>

#include "meetings/meeting_defaults.hpp"
#include "runtime/environment.hpp"

namespace aedilis::meetings {

// Where Concordia confirms that somebody is a member of the Discord server.
struct DiscordHandoffConfig {
	std::string concordia_origin;	// without a trailing slash
	std::string guild_id;
};

struct MeetingConfig {
	std::string public_origin;			// of AEDILIS_PUBLIC_URL, without a trailing slash
	bool is_https = false;				// whether browsers reach Aedilis over HTTPS
	std::string cernere_public_url;		// where browsers open Cernere's sign-in, "" when not configured
	std::string cernere_client_id;
	std::string google_client_id;		// "" when not configured
	std::optional<DiscordHandoffConfig> discord_handoff;	// nullopt while answers through Discord are off
	bool sends_notices = false;			// whether the Discord bot is configured
	std::chrono::milliseconds notice_interval{0};
	int max_notice_attempts = 0;
};

// Throws runtime::StartupError with Node's sentences, in Node's order. They never contain a value.
[[nodiscard]] MeetingConfig read_meeting_config(const runtime::Environment& env, const MeetingDefaults& defaults);

}
