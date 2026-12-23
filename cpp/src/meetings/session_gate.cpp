#include "meetings/session_gate.hpp"

#include <cstddef>
#include <optional>
#include <string_view>
#include <utility>

#include "booking_access/booking_context.hpp"
#include "cernere/authority_http.hpp"
#include "http/header_text.hpp"
#include "meetings/actor_resolution.hpp"
#include "meetings/meeting_cookies.hpp"
#include "meetings/meeting_guard.hpp"
#include "meetings/meeting_refusal.hpp"
#include "meetings/meeting_store.hpp"
#include "meetings/operation_policy.hpp"
#include "meetings/request_gate.hpp"
#include "meetings/response_store.hpp"
#include "portus/id.hpp"
#include "portus/text.hpp"

namespace aedilis::meetings {

namespace {

using booking_access::RouteIdentities;
using persistence::SqlSession;

constexpr std::string_view kMeetingsPath = "/api/meetings";

// /(?:^|;\s*)cernere_token=/ on the cookie header.
bool has_token_cookie(std::string_view cookies) {
	constexpr std::string_view kTokenCookie = "cernere_token=";
	for (std::size_t at = cookies.find(kTokenCookie); at != std::string_view::npos;
			at = cookies.find(kTokenCookie, at + 1)) {
		std::string_view before = cookies.substr(0, at);
		if (before.empty()) return true;
		while (!before.empty() && http::is_latin1_space(before.back())) before.remove_suffix(1);
		if (before.ends_with(';')) return true;
	}
	return false;
}

// The path of the operation table: "/" for the collection.
std::string_view operation_path(std::string_view path) {
	if (path.starts_with(kMeetingsPath)) path.remove_prefix(kMeetingsPath.size());
	return path.empty() ? std::string_view("/") : path;
}

MeetingActor actor_of(const MeetingServices& services, const portus::RequestContext& ctx, SqlSession& database,
	const RouteIdentities& identities) {
	return resolve_actor(database, ctx, identities, *services.tokens, services.booking_context_secret);
}

RouteIdentities identities_of(const MeetingSession& session) {
	const cernere::CernereUser& user = session.grant.user;
	RouteIdentities identities;
	identities.meeting = auth::AuthIdentity{.user_id = user.id, .role = user.role,
		.display_name = user.display_name, .project_key = std::string(cernere::kProjectKey)};
	return identities;
}

// Whether the user may do this to the meeting and the answer it names, as the data is now.
bool may_operate(const MeetingOperation& operation, const std::string& user_id, const MeetingActor& actor,
	SqlSession& database) {
	if (actor.user_id() != user_id) return false;
	if (operation.meeting_id.empty()) return true;	// the handler limits what it does to the user's own data
	require_readable(database, actor, operation.meeting_id);
	if (operation.needs_owner && !actor.owns(require_meeting(database, operation.meeting_id).owner_id)) return false;
	if (operation.response_id.empty()) return true;
	const std::optional<MeetingResponse> response =
		find_response(database, operation.meeting_id, operation.response_id);
	return response && actor.owns(response->owner_id);
}

MeetingSession check_session(const MeetingServices& services, const std::string& id,
	portus::HeaderList& reply_headers) {
	try {
		return services.sessions->check(id);
	} catch (...) {
		// The request fails with it. It must not go on as a guest's.
		reply_headers.push_back(expired_session_cookie());
		throw;
	}
}

}

void refuse_old_credentials(const portus::RequestContext& ctx, const RouteIdentities& identities) {
	if (http::header_value(ctx.headers, booking_access::kBookingContextHeader)) return;
	if (ctx.headers.find("authorization") || has_token_cookie(http::cookie_header(ctx.headers))
		|| identities.authenticated) {
		throw MeetingRefusal(401, "会議専用のログインをやり直してください");
	}
}

portus::Reply call_route(const MeetingServices& services, const MeetingRoute& route,
	const portus::RequestContext& ctx, SqlSession& database, const RouteIdentities& identities,
	portus::HeaderList& reply_headers) {
	MeetingRequest request{.ctx = ctx, .database = database, .actor = {}, .reply_headers = reply_headers};
	if (route.access >= MeetingAccess::Actor) request.actor = actor_of(services, ctx, database, identities);
	if (route.access >= MeetingAccess::Reader) require_readable(database, request.actor, request.meeting_id());
	if (route.access == MeetingAccess::GlabEvent && !request.actor.principal.is_from_glab) {
		throw MeetingRefusal(403, "GLABから操作してください");
	}
	return route.handler(services, request);
}

portus::Reply call_route_with_session(const MeetingServices& services, const MeetingRoute& route,
	const portus::RequestContext& ctx, const std::string& session_id, portus::HeaderList& reply_headers) {
	if (http::header_value(ctx.headers, booking_access::kBookingContextHeader)) {
		throw MeetingRefusal(403, "認証経路を混在させないでください");
	}
	const RouteIdentities identities = identities_of(check_session(services, session_id, reply_headers));
	const std::string& user_id = identities.meeting->user_id;
	const MeetingOperation operation = meeting_operation(ctx.method, operation_path(ctx.path));
	const cernere::ServiceOperation requested{.action = operation.action, .resource = ctx.target,
		.body = is_reading(ctx) ? std::string() : portus::utf8_decode_lossy(ctx.body),
		.request_id = portus::uuidv4()};
	const auto is_authorized = [&](SqlSession& database) {
		return may_operate(operation, user_id, actor_of(services, ctx, database, identities), database);
	};
	std::optional<portus::Reply> reply;
	services.sessions->run(session_id, requested, operation.risk, [&] { return is_authorized(*services.database); },
		[&](const MeetingSessions::Check& is_current) {
			if (route.prepare) route.prepare(services, ctx, user_id);
			reply = services.database->transact([&](SqlSession& session) {
				// Cernere has given its permit; everything it was given for may have changed since.
				if (!is_current() || !is_authorized(session) || !is_current()) {
					throw MeetingRefusal(403, "対象を操作する権限がありません");
				}
				return call_route(services, route, ctx, session, identities, reply_headers);
			});
		});
	return std::move(*reply);
}

}
