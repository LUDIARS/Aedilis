#pragma once
// What the caller of a delegated operation may do with the meeting it names, as the data is now.
#include "glab/delegated_call.hpp"
#include "glab/glab_operation.hpp"
#include "meetings/meeting_actor.hpp"
#include "meetings/meeting_store.hpp"
#include "persistence/sql_session.hpp"

namespace aedilis::glab {

// The meeting {id}. Throws meetings::MeetingRefusal: 404 when there is none that the actor may see, 403 when the
// operation is for its owner only and the actor is not.
[[nodiscard]] meetings::Meeting require_permitted_meeting(persistence::SqlSession& session,
	const GlabOperation& operation, const DelegatedCall& call, const meetings::MeetingActor& actor);

}
