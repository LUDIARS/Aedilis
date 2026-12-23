#include "meet/meet_gate.hpp"

#include <string>
#include <utility>

#include "booking_access/booking_context.hpp"
#include "cernere/authority_http.hpp"
#include "http/header_text.hpp"
#include "meetings/meeting_refusal.hpp"

namespace aedilis::meet {

using meetings::MeetingRefusal;

std::optional<std::vector<booking_access::BookingGroup>> glab_groups(const MeetServices& services,
	const portus::RequestContext& ctx, const booking_access::RouteIdentities& identities) {
	if (!http::header_value(ctx.headers, booking_access::kBookingContextHeader)) return std::nullopt;
	try {
		const std::optional<auth::AuthIdentity> caller =
			booking_access::booking_identity(ctx, *services.tokens, identities);
		return booking_access::booking_principal(ctx, caller, services.booking_context_secret).groups;
	} catch (const booking_access::InvalidBookingContext&) {
		throw MeetingRefusal(403, "GLabからの依頼を確認できません");
	}
}

void require_trusted_request(const portus::RequestContext& ctx, bool is_from_glab, std::string_view public_origin) {
	if (ctx.method == "GET") return;
	const bool is_from_us = is_from_glab || http::header_value(ctx.headers, "origin") == public_origin;
	const bool is_json = http::header_value(ctx.headers, "content-type").value_or("").starts_with("application/json");
	if (!is_from_us || !is_json) throw MeetingRefusal(403, "同じサイトから操作してください");
}

void require_own_project(const auth::AuthIdentity& caller) {
	if (caller.project_key != cernere::kProjectKey) throw MeetingRefusal(403, "Aeへログインしてください");
}

}
