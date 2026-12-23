#pragma once
// Asking Concordia who came over from Discord (discord-handoff.ts; meetings-session.md §4.3, §7.12).
#include <string>
#include <string_view>

#include "http/http_call.hpp"
#include "meetings/discord_respondent_store.hpp"
#include "meetings/meeting_config.hpp"
#include "portus/json.hpp"

namespace aedilis::meetings {

// What the one-time code was issued for.
struct DiscordHandoff {
	std::string code;
	std::string meeting_id;
	std::string audience;	// our public origin
};

// Whether text is /^[A-Za-z0-9_-]{43}$/.
[[nodiscard]] bool is_handoff_code(std::string_view text) noexcept;

// The member a proof names. Throws MeetingRefusal (403) unless the proof is for this meeting, this service and the
// configured Discord server.
[[nodiscard]] DiscordMember read_discord_proof(const portus::Json& proof, const DiscordHandoff& handoff,
	std::string_view guild_id);

// Use up the code at Concordia. Blocks for at most 8 s and is never repeated: after a failure the code may be used
// up. Throws MeetingRefusal: 503 when Concordia cannot be reached, 403 when it refuses the code or its proof does not
// hold. Throws portus::JsonError for an answer that is not JSON.
[[nodiscard]] DiscordMember consume_discord_handoff(const http::HttpCall& ask_concordia,
	const DiscordHandoffConfig& config, const DiscordHandoff& handoff);

}
