#pragma once
// Running a request with the meeting session of its browser (scopedMeetings in scoped-middleware.ts;
// meetings-session.md §2.3.0).
#include <string>

#include "booking_access/request_principal.hpp"
#include "meetings/meeting_request.hpp"
#include "meetings/meeting_services.hpp"
#include "persistence/sql_session.hpp"
#include "portus/http.hpp"
#include "portus/http_message.hpp"

namespace aedilis::meetings {

// Throws MeetingRefusal (401) for a direct request with a Cernere token, which the meetings no longer accept. It must
// not silently count as a guest's.
void refuse_old_credentials(const portus::RequestContext& ctx, const booking_access::RouteIdentities& identities);

// Check the route's access for the caller in identities and call its handler.
[[nodiscard]] portus::Reply call_route(const MeetingServices& services, const MeetingRoute& route,
	const portus::RequestContext& ctx, persistence::SqlSession& database,
	const booking_access::RouteIdentities& identities, portus::HeaderList& reply_headers);

// Check the session with Cernere, have Cernere permit the operation, and call the route in one transaction with the
// check of the current permissions. Throws what MeetingSessions and the handler throw, and MeetingRefusal (403) when
// the operation is not possible for this user. When the session has ended its cookie is removed.
[[nodiscard]] portus::Reply call_route_with_session(const MeetingServices& services, const MeetingRoute& route,
	const portus::RequestContext& ctx, const std::string& session_id, portus::HeaderList& reply_headers);

}
