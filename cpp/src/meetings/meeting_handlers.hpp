#pragma once
// The handlers of meetings (routes.ts; meetings-core.md §2.4–§2.5). All are MeetingHandler.
#include "meetings/meeting_request.hpp"
#include "portus/http.hpp"

namespace aedilis::meetings {

// GET /mine: what the caller holds or has answered, as {id, title, state, updated_at}.
[[nodiscard]] portus::Reply get_own_meetings(const MeetingServices& services, MeetingRequest& request);
// GET /: the recent meetings the caller may see, in full. Others' meetings from before audiences are left out.
[[nodiscard]] portus::Reply get_meetings(const MeetingServices& services, MeetingRequest& request);
// POST /
[[nodiscard]] portus::Reply post_meeting(const MeetingServices& services, MeetingRequest& request);
// GET /{id}
[[nodiscard]] portus::Reply get_meeting(const MeetingServices& services, MeetingRequest& request);
// PATCH /{id}
[[nodiscard]] portus::Reply patch_meeting(const MeetingServices& services, MeetingRequest& request);
// POST /{id}/finalize
[[nodiscard]] portus::Reply post_final_date(const MeetingServices& services, MeetingRequest& request);
// DELETE /{id}: the meeting stays, as cancelled.
[[nodiscard]] portus::Reply delete_meeting(const MeetingServices& services, MeetingRequest& request);

}
