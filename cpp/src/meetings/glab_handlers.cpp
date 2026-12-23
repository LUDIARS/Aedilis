#include "meetings/glab_handlers.hpp"

#include <string>

#include "http/node_reply.hpp"
#include "meetings/body_fields.hpp"
#include "meetings/glab_handoff.hpp"
#include "meetings/meeting_input.hpp"
#include "meetings/ok_reply.hpp"
#include "portus/util.hpp"

namespace aedilis::meetings {

using persistence::SqlSession;

portus::Reply post_glab_finalization(const MeetingServices&, MeetingRequest& request) {
	const portus::Json body = object_body(request.ctx);
	const std::string slot_id = read_text(body.at("slotId"), kMaxSlotIdLength, TextRule::Required);
	const std::int64_t revision = read_revision(body.at("revision"));
	return http::json_reply(request.database.transact([&](SqlSession& session) {
		return finalize_for_glab(session, request.meeting_id(), slot_id, revision, request.actor, portus::now_ms());
	}));
}

portus::Reply post_glab_cancellation(const MeetingServices&, MeetingRequest& request) {
	request.database.transact([&](SqlSession& session) {
		cancel_for_glab(session, request.meeting_id(), request.actor, portus::now_ms());
	});
	return ok_reply();
}

}
