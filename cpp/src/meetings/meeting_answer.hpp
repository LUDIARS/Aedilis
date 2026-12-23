#pragma once
// Answering a request to the meeting API (the middleware and onError in routes.ts; meetings-core.md §2.1).
#include "booking_access/request_principal.hpp"
#include "meetings/meeting_request.hpp"
#include "meetings/meeting_services.hpp"
#include "persistence/sql_session.hpp"
#include "portus/http.hpp"
#include "portus/http_message.hpp"

namespace aedilis::meetings {

// Run every check of the route and its handler. database is the one of the services, or the transaction the caller
// has opened for the request. Throws what the handler throws.
[[nodiscard]] portus::Reply perform_meeting_request(const MeetingServices& services, const MeetingRoute& route,
	const portus::RequestContext& ctx, persistence::SqlSession& database,
	const booking_access::RouteIdentities& identities, portus::HeaderList& reply_headers);

// perform_meeting_request for a direct request, with every failure as a reply. Nothing about an unexpected failure
// reaches the caller; its kind is logged. No answer may be cached.
[[nodiscard]] portus::Reply answer_meeting_request(const MeetingServices& services, const MeetingRoute& route,
	const portus::RequestContext& ctx);

}
