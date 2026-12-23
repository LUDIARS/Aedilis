#include "glab/managed_meet_target.hpp"

#include <utility>

#include "glab/glab_replies.hpp"
#include "glab/meeting_permission.hpp"
#include "meet/meet_answer.hpp"
#include "meet/space_handlers.hpp"
#include "meetings/actor_resolution.hpp"

namespace aedilis::glab {

namespace {

void require_permission(const meet::MeetServices& services, const GlabOperation& operation,
	const DelegatedCall& call) {
	call.assert_active();
	booking_access::BookingPrincipal principal = signed_principal(call, services.booking_context_secret);
	if (operation.id == PathId::Meeting) {
		services.database->transact([&](persistence::SqlSession& session) {
			const meetings::MeetingActor actor = meetings::registered_actor(session, std::move(principal));
			const meetings::Meeting meeting = require_permitted_meeting(session, operation, call, actor);
			if (operation.needs_owner) meet::require_online_meeting(meeting);
		});
	}
	call.assert_active();
}

}

portus::Reply run_managed_meet_operation(const GlabServices& services, meet::MeetHandler handler,
	const GlabOperation& operation, const DelegatedCall& call) {
	const meet::MeetOperation scope{
		.assert_current = [&] { require_permission(*services.meet, operation, call); },
		.expires_at = call.expires_at,
		.cancel = call.ctx.disconnected,
	};
	const auto work = [&] {
		scope.assert_current();
		portus::Reply reply = meet::answer_delegated_meet_request(*services.meet, handler, call.ctx, call.caller, scope);
		scope.assert_current();
		return reply;
	};
	return reply_of(work, "current_meet_operation_unconfirmed", services.log);
}

}
