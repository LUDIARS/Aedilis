#pragma once
// The check of every request that changes something in the meetings, before anything else looks at it (the second
// middleware in routes.ts; meetings-session.md §2.2).
#include "booking_access/request_principal.hpp"
#include "meetings/meeting_services.hpp"
#include "portus/http.hpp"

namespace aedilis::meetings {

// Whether the request only reads: GET, HEAD and OPTIONS.
[[nodiscard]] bool is_reading(const portus::RequestContext& ctx) noexcept;

// Let a changing request pass only when it comes from our own pages, or from GLab with a valid assertion, carries
// JSON, and its address has not made too many. Throws MeetingRefusal (403, 400, 429) and
// booking_access::InvalidBookingContext.
void require_trusted_change(const MeetingServices& services, const portus::RequestContext& ctx,
	const booking_access::RouteIdentities& identities);

}
