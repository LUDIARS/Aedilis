#include "glab/meeting_target.hpp"

#include <exception>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>

#include "glab/glab_replies.hpp"
#include "glab/meeting_permission.hpp"
#include "meetings/actor_resolution.hpp"
#include "meetings/meeting_answer.hpp"
#include "meetings/meeting_refusal.hpp"
#include "meetings/meeting_routes.hpp"
#include "meetings/response_store.hpp"

namespace aedilis::glab {

namespace {

using persistence::SqlSession;

constexpr std::string_view kMeetings = "/meetings";

// Undoes the transaction of an operation that was refused, and carries the refusal out of it.
class RefusedOperation : public std::exception {
public:
	explicit RefusedOperation(portus::Reply refusal) : reply(std::move(refusal)) {}

	portus::Reply reply;
};

// The row of the direct API that does the same.
const meetings::MeetingRoute& direct_route(const GlabOperation& operation) {
	const std::string_view path = std::string_view(operation.path).substr(kMeetings.size());
	for (const meetings::MeetingRoute& route : meetings::meeting_route_table()) {
		if (std::string_view(route.method) == operation.method && route.path == path) return route;
	}
	throw std::logic_error("no meeting route for a delegated operation");
}

void require_permission(SqlSession& session, const GlabOperation& operation, const DelegatedCall& call,
	std::string_view context_secret) {
	const meetings::MeetingActor actor =
		meetings::registered_actor(session, signed_principal(call, context_secret));
	if (operation.id != PathId::Meeting) return;	// the handler limits what it does to the caller's own data
	const meetings::Meeting meeting = require_permitted_meeting(session, operation, call, actor);
	const portus::Json* const response_id = call.ctx.params.find("response");
	if (!response_id) return;
	const std::optional<meetings::MeetingResponse> response =
		meetings::find_response(session, meeting.id, response_id->as_string());
	if (!response || !actor.owns(response->owner_id)) {
		throw meetings::MeetingRefusal(403, "回答を編集する権限がありません");
	}
}

portus::Reply perform(const meetings::MeetingServices& services, const GlabOperation& operation,
	const DelegatedCall& call) {
	const meetings::MeetingRoute& route = direct_route(operation);
	return services.database->transact([&](SqlSession& session) {
		require_permission(session, operation, call, services.booking_context_secret);
		call.assert_active();
		portus::Reply reply =
			meetings::answer_meeting_request(services, route, call.ctx, session, {.authenticated = call.caller});
		if (reply.status < 200 || reply.status > 299) throw RefusedOperation(std::move(reply));
		// Everything may have ended while the handler worked.
		static_cast<void>(signed_principal(call, services.booking_context_secret));
		call.assert_active();
		return reply;
	});
}

}

portus::Reply run_meeting_operation(const GlabServices& services, const GlabOperation& operation,
	const DelegatedCall& call) {
	const auto work = [&]() -> portus::Reply {
		try {
			return perform(*services.meetings, operation, call);
		} catch (const RefusedOperation& refused) {
			return refused.reply;
		}
	};
	return reply_of(work, "current_meeting_operation_unconfirmed", services.log);
}

}
