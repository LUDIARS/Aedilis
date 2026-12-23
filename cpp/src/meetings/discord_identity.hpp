#pragma once
// The Discord account a user has linked in Cernere (discordIdentity in discord.ts; meetings-session.md §4.2).
#include <string>

#include "cernere/project_requests.hpp"

namespace aedilis::meetings {

// The account's ID. It is asked for every time and never stored. Blocks. Throws MeetingRefusal: 503 when Cernere does
// not answer or does not permit the question, 409 when no account is linked.
[[nodiscard]] std::string linked_discord_id(const cernere::ProjectRequest& ask_cernere, const std::string& user_id);

}
