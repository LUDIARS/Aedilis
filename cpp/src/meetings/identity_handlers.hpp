#pragma once
// The browser's identity (routes.ts; meetings-session.md §2.3). All are MeetingHandler.
#include "meetings/meeting_request.hpp"
#include "portus/http.hpp"

namespace aedilis::meetings {

// POST /session: make sure the caller can own something, as {linked, notifications}.
[[nodiscard]] portus::Reply post_identity(const MeetingServices& services, MeetingRequest& request);
// POST /session/link: what this browser made as a guest becomes the signed-in user's.
[[nodiscard]] portus::Reply post_identity_link(const MeetingServices& services, MeetingRequest& request);

}
