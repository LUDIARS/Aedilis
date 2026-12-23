#include "glab/meeting_permission.hpp"

#include <string>

#include "meetings/meeting_guard.hpp"

namespace aedilis::glab {

meetings::Meeting require_permitted_meeting(persistence::SqlSession& session, const GlabOperation& operation,
	const DelegatedCall& call, const meetings::MeetingActor& actor) {
	const std::string& id = call.ctx.params.at("id").as_string();
	meetings::require_readable(session, actor, id);
	meetings::Meeting meeting = meetings::require_meeting(session, id);
	if (operation.needs_owner) meetings::require_owner(actor, meeting.owner_id);
	return meeting;
}

}
