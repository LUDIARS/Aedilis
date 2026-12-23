#include "booking_access/request_principal.hpp"

#include <string>

#include "auth/authenticated_route.hpp"
#include "booking_access/booking_context.hpp"
#include "http/header_text.hpp"
#include "http/request_target.hpp"
#include "portus/text.hpp"

namespace aedilis::booking_access {

namespace {

constexpr std::string_view kMeetingApiPrefix = "/api/meetings";

// The text Node hashes: the body as Request.text() decodes it, and nothing for GET and HEAD.
std::string signed_body(const portus::RequestContext& ctx) {
	if (ctx.method == "GET" || ctx.method == "HEAD") return {};
	return portus::utf8_decode_lossy(ctx.body);
}

}

bool is_direct_meeting(const portus::RequestContext& ctx) {
	return ctx.path.starts_with(kMeetingApiPrefix) && !http::header_value(ctx.headers, kBookingContextHeader);
}

std::optional<auth::AuthIdentity> booking_identity(const portus::RequestContext& ctx,
	const auth::TokenVerifier& verifier, const RouteIdentities& identities) {
	if (is_direct_meeting(ctx)) return identities.meeting;
	if (identities.authenticated) return identities.authenticated;
	return auth::optional_identity(ctx.headers, verifier);
}

BookingPrincipal booking_principal(const portus::RequestContext& ctx,
	const std::optional<auth::AuthIdentity>& caller, std::string_view context_secret, std::int64_t now_ms) {
	BookingPrincipal principal;
	if (caller) principal.user_id = caller->user_id;
	const std::optional<std::string> assertion = http::header_value(ctx.headers, kBookingContextHeader);
	if (!assertion) return principal;
	if (!caller || !http::is_canonical_request_target(ctx.target)) throw InvalidBookingContext();
	const std::string body = signed_body(ctx);
	principal.groups = verify_booking_context(*assertion, context_secret,
		{.user_id = caller->user_id, .method = ctx.method, .target = ctx.target, .body = body}, now_ms);
	principal.is_from_glab = true;
	return principal;
}

}
