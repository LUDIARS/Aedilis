#include "meetings/meeting_answer.hpp"

#include <exception>
#include <iterator>
#include <optional>
#include <string>
#include <utility>

#include "http/node_reply.hpp"
#include "meetings/actor_resolution.hpp"
#include "meetings/failure_name.hpp"
#include "meetings/meeting_cookies.hpp"
#include "meetings/meeting_refusal.hpp"
#include "meetings/request_gate.hpp"
#include "meetings/session_gate.hpp"

namespace aedilis::meetings {

namespace {

portus::Reply perform(const MeetingServices& services, const MeetingRoute& route, const portus::RequestContext& ctx,
	persistence::SqlSession& database, const booking_access::RouteIdentities& identities,
	portus::HeaderList& reply_headers) {
	require_trusted_change(services, ctx, identities);
	if (route.access != MeetingAccess::Login) {
		refuse_old_credentials(ctx, identities);
		if (const std::optional<std::string> session_id = read_cookie(ctx.headers, kSessionCookie)) {
			return call_route_with_session(services, route, ctx, *session_id, reply_headers);
		}
	}
	if (route.prepare) {
		const MeetingActor actor =
			resolve_actor(database, ctx, identities, *services.tokens, services.booking_context_secret);
		route.prepare(services, ctx, actor.user_id());
	}
	return call_route(services, route, ctx, database, identities, reply_headers);
}

}

portus::Reply answer_meeting_request(const MeetingServices& services, const MeetingRoute& route,
	const portus::RequestContext& ctx, persistence::SqlSession& database,
	const booking_access::RouteIdentities& identities) {
	portus::HeaderList reply_headers = {{"Cache-Control", "no-store"}};
	portus::Reply reply;
	try {
		reply = perform(services, route, ctx, database, identities, reply_headers);
	} catch (const MeetingRefusal& refusal) {
		reply = http::error_reply(refusal.status(), refusal.what());
	} catch (const portus::JsonError&) {
		// Also JSON that another service or the database gave, as in Node.
		reply = http::error_reply(400, "入力形式が不正です");
	} catch (const std::exception& error) {
		services.log.error("[meetings] request failed " + std::string(failure_name(error)));
		reply = http::error_reply(503, "処理結果を確認できませんでした。再送前に現在の状態を確認してください");
	}
	reply.headers.insert(reply.headers.end(), std::make_move_iterator(reply_headers.begin()),
		std::make_move_iterator(reply_headers.end()));
	return reply;
}

}
