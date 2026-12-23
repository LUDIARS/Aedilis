#pragma once
// Answering one meeting as a member of the Discord server (discord-handoff.ts). All are MeetingHandler.
#include "meetings/meeting_request.hpp"
#include "portus/http.hpp"

namespace aedilis::meetings {

// POST /{id}/discord-handoff: the one-time code of the Discord button becomes a cookie for this meeting.
[[nodiscard]] portus::Reply post_discord_handoff(const MeetingServices& services, MeetingRequest& request);
// DELETE /{id}/discord-session: the cookie ends. The answer stays.
[[nodiscard]] portus::Reply delete_discord_session(const MeetingServices& services, MeetingRequest& request);

}
