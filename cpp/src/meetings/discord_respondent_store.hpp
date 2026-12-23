#pragma once
// meeting_discord_respondent: people who answer one meeting as a member of the Discord server, without a Cernere
// account (discord-respondent.ts; meetings-session.md §7.9). Every function throws persistence::DatabaseError.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "persistence/sql_session.hpp"

namespace aedilis::meetings {

// Who Concordia says answers.
struct DiscordMember {
	std::string user_id;	// Discord's ID; never shown to anybody
	std::string guild_id;
	std::string display_name;
};

// The display name of the participant who owns the identity, if they were invited to this meeting.
[[nodiscard]] std::optional<std::string> find_discord_name(persistence::SqlSession& session,
	std::string_view meeting_id, std::string_view owner_id);

// The identity of the member in the meeting: the same one as last time, with the name of today, or a new one.
// Call it in a transaction. Returns the identity's ID.
[[nodiscard]] std::string ensure_discord_respondent(persistence::SqlSession& session, std::string_view meeting_id,
	const DiscordMember& member, std::int64_t now_ms);

}
