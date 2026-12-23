#pragma once
// The handlers of answers to a meeting (routes.ts; meetings-core.md §2.5). All are MeetingHandler.
#include "meetings/meeting_request.hpp"
#include "portus/http.hpp"

namespace aedilis::meetings {

// POST /{id}/responses
[[nodiscard]] portus::Reply post_response(const MeetingServices& services, MeetingRequest& request);
// PATCH /{id}/responses/{response}
[[nodiscard]] portus::Reply patch_response(const MeetingServices& services, MeetingRequest& request);
// DELETE /{id}/responses/{response}
[[nodiscard]] portus::Reply delete_response(const MeetingServices& services, MeetingRequest& request);

}
