#include "meetings/request_gate.hpp"

#include <optional>
#include <string>
#include <string_view>

#include "booking_access/booking_context.hpp"
#include "http/header_text.hpp"
#include "meetings/meeting_refusal.hpp"
#include "portus/util.hpp"

namespace aedilis::meetings {

namespace {

// /\/session(?:\/|$)/ on the path: GLab may not take part in a login.
bool is_session_path(std::string_view path) {
	constexpr std::string_view kSession = "/session";
	return path.ends_with(kSession) || path.find("/session/") != std::string_view::npos;
}

bool is_from_glab(const MeetingServices& services, const portus::RequestContext& ctx,
	const booking_access::RouteIdentities& identities) {
	if (is_session_path(ctx.path) || !http::header_value(ctx.headers, booking_access::kBookingContextHeader)) {
		return false;
	}
	const std::optional<auth::AuthIdentity> caller =
		booking_access::booking_identity(ctx, *services.tokens, identities);
	return booking_access::booking_principal(ctx, caller, services.booking_context_secret).user_id.has_value();
}

bool is_from_our_pages(const portus::RequestContext& ctx, std::string_view public_origin) {
	return http::header_value(ctx.headers, "origin") == public_origin
		&& http::header_value(ctx.headers, "sec-fetch-site") != "cross-site";
}

bool has_json_type(const portus::RequestContext& ctx) {
	const std::string type = http::header_value(ctx.headers, "content-type").value_or("");
	return portus::to_lower(type).starts_with("application/json");
}

}

bool is_reading(const portus::RequestContext& ctx) noexcept {
	return ctx.method == "GET" || ctx.method == "HEAD" || ctx.method == "OPTIONS";
}

void require_trusted_change(const MeetingServices& services, const portus::RequestContext& ctx,
	const booking_access::RouteIdentities& identities) {
	if (is_reading(ctx)) return;
	if (!is_from_glab(services, ctx, identities) && !is_from_our_pages(ctx, services.config.public_origin)) {
		throw MeetingRefusal(403, "同じサイトから操作してください");
	}
	if (!has_json_type(ctx)) throw MeetingRefusal(400, "JSON形式で送信してください");
	services.rate->count(ctx.remote_addr.empty() ? "unknown" : ctx.remote_addr, portus::now_ms());
}

}
