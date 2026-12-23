#include "meetings/response_handlers.hpp"

#include <string>

#include "meetings/actor_resolution.hpp"
#include "meetings/body_fields.hpp"
#include "meetings/meeting_store.hpp"
#include "meetings/ok_reply.hpp"
#include "meetings/response_changes.hpp"
#include "meetings/response_input.hpp"
#include "portus/util.hpp"

namespace aedilis::meetings {

namespace {

using persistence::SqlSession;

std::string response_id(const MeetingRequest& request) {
	return request.ctx.params.at("response").as_string();
}

}

portus::Reply post_response(const MeetingServices& services, MeetingRequest& request) {
	const portus::Json body = object_body(request.ctx);
	const std::string& id = request.meeting_id();
	request.database.transact([&](SqlSession& session) {
		const Meeting meeting = require_meeting(session, id);
		const std::int64_t now_ms = portus::now_ms();
		// Only a user gets an identity here. A guest's browser has asked for its own before (POST /session).
		if (request.actor.user_id()) {
			ensure_identity(session, request.actor, services.config.is_https, request.reply_headers, now_ms);
		}
		const ResponseInput input = read_response_input(body, meeting.slots());
		add_response(session, id, input, read_revision(body.at("meetingRevision")), request.actor, now_ms);
	});
	return ok_reply(201);
}

portus::Reply patch_response(const MeetingServices&, MeetingRequest& request) {
	const portus::Json body = object_body(request.ctx);
	const std::string& id = request.meeting_id();
	request.database.transact([&](SqlSession& session) {
		const Meeting meeting = require_meeting(session, id);
		const ResponseInput input = read_response_input(body, meeting.slots());
		const ResponseVersion response{response_id(request), read_revision(body.at("revision"))};
		change_response(session, id, response, input, read_revision(body.at("meetingRevision")), request.actor,
			portus::now_ms());
	});
	return ok_reply();
}

portus::Reply delete_response(const MeetingServices&, MeetingRequest& request) {
	const ResponseVersion response{response_id(request), read_revision(object_body(request.ctx).at("revision"))};
	request.database.transact([&](SqlSession& session) {
		delete_response(session, request.meeting_id(), response, request.actor, portus::now_ms());
	});
	return ok_reply();
}

}
