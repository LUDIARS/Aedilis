#pragma once
// The checks before every handler of managed Meet (the middleware in routes.ts; meet.md §2.0). Each throws
// MeetingRefusal.
#include <optional>
#include <string_view>
#include <vector>

#include "auth/auth_identity.hpp"
#include "booking_access/booking_group.hpp"
#include "booking_access/request_principal.hpp"
#include "meet/meet_services.hpp"
#include "portus/http.hpp"

namespace aedilis::meet {

// The groups that GLab signed for exactly this request and the user it comes from, or nullopt without GLab's header.
// 403 when the header is not valid: such a request must not pass as a direct one. identities name the user when the
// request carries no token of theirs.
[[nodiscard]] std::optional<std::vector<booking_access::BookingGroup>> glab_groups(const MeetServices& services,
	const portus::RequestContext& ctx, const booking_access::RouteIdentities& identities);

// 403 unless a change comes from our own pages or through GLab, as JSON, which no other site can send. HEAD counts as a
// change, as in Node.
void require_trusted_request(const portus::RequestContext& ctx, bool is_from_glab, std::string_view public_origin);

// 403 for a token that Cernere made for another service.
void require_own_project(const auth::AuthIdentity& caller);

}
