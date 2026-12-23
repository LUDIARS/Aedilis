#pragma once
// The caller of a booking request: which identity counts on which path, and the GLab groups that go with it
// (readIdentity, bookingPrincipal; auth.md §2.3.3, §2.3.6).
#include <cstdint>
#include <optional>
#include <string_view>

#include "auth/auth_identity.hpp"
#include "auth/token_verifier.hpp"
#include "booking_access/booking_group.hpp"
#include "portus/http.hpp"
#include "portus/util.hpp"

namespace aedilis::booking_access {

// Identities the route has already established for this request.
struct RouteIdentities {
	std::optional<auth::AuthIdentity> authenticated;	// require_auth or a GLab delegation
	std::optional<auth::AuthIdentity> meeting;			// Aedilis' own meeting session
};

// A request to the meeting pages' API that does not come through GLab: the path starts with "/api/meetings"
// (a plain prefix, as in Node) and there is no GLab assertion. Such a request is identified by its meeting session
// only; a Cernere token on it is ignored.
[[nodiscard]] bool is_direct_meeting(const portus::RequestContext& ctx);

// The identity that counts for a booking decision, or nullopt for an anonymous visitor.
[[nodiscard]] std::optional<auth::AuthIdentity> booking_identity(const portus::RequestContext& ctx,
	const auth::TokenVerifier& verifier, const RouteIdentities& identities);

// The caller with the groups of the GLab assertion, if there is one. context_secret is GLAB_AEDILIS_CONTEXT_SECRET
// ("" when unset). Throws InvalidBookingContext when an assertion is present and not valid for this request and
// this caller.
[[nodiscard]] BookingPrincipal booking_principal(const portus::RequestContext& ctx,
	const std::optional<auth::AuthIdentity>& caller, std::string_view context_secret,
	std::int64_t now_ms = portus::now_ms());

}
