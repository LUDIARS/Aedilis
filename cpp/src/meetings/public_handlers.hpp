#pragma once
// What the meeting pages read before anybody signs in (routes.ts; meetings-core.md §2.3). All are MeetingHandler.
#include "meetings/meeting_request.hpp"
#include "portus/http.hpp"

namespace aedilis::meetings {

// GET /config: the addresses and public client IDs the pages work with.
[[nodiscard]] portus::Reply get_public_settings(const MeetingServices& services, MeetingRequest& request);
// GET /facilities: the facilities a venue can refer to.
[[nodiscard]] portus::Reply get_public_facilities(const MeetingServices& services, MeetingRequest& request);

}
