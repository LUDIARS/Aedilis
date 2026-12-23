#pragma once
// server/meetings/settings.json: the meeting settings that operators edit in the checkout
// (spec/setup/meeting-integrations.md). It holds no secret.
#include <chrono>
#include <filesystem>
#include <string>
#include <string_view>

#include "portus/json.hpp"

namespace aedilis::meetings {

struct MeetingDefaults {
	std::string cernere_public_url;		// "" when the popup of Cernere has no address of its own
	bool is_discord_enabled = false;
	std::chrono::milliseconds notice_interval{0};
	int max_notice_attempts = 0;
};

// Throws runtime::StartupError naming the key that is missing or has another type or an unusable value.
[[nodiscard]] MeetingDefaults read_meeting_defaults(const portus::Json& settings);

// The file under the working directory. Throws runtime::StartupError when it is missing or not usable.
[[nodiscard]] MeetingDefaults load_meeting_defaults(const std::filesystem::path& cwd);

}
