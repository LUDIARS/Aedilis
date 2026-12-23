#include "meetings/identity_handlers.hpp"

#include <algorithm>

#include "http/node_reply.hpp"
#include "meetings/actor_resolution.hpp"
#include "meetings/ok_reply.hpp"
#include "portus/util.hpp"

namespace aedilis::meetings {

using persistence::SqlSession;

portus::Reply post_identity(const MeetingServices& services, MeetingRequest& request) {
	MeetingActor& actor = request.actor;
	request.database.transact([&](SqlSession& session) {
		ensure_identity(session, actor, services.config.is_https, request.reply_headers, portus::now_ms());
	});
	return http::json_reply(portus::Json::object({
		{"linked", actor.user_id().has_value()},
		{"notifications", std::ranges::any_of(actor.identities, &MeetingIdentity::wants_notices)},
	}));
}

portus::Reply post_identity_link(const MeetingServices& services, MeetingRequest& request) {
	request.database.transact([&](SqlSession& session) {
		link_browser(session, request.ctx.headers, request.actor, services.config.is_https, request.reply_headers,
			portus::now_ms());
	});
	return ok_reply();
}

}
