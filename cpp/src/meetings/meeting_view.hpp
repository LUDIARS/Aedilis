#pragma once
// A meeting as its page shows it to one person (view in repository.ts; meetings-core.md §3.3 R-view).
#include <string>

#include "meetings/meeting_actor.hpp"
#include "persistence/sql_session.hpp"
#include "portus/json.hpp"

namespace aedilis::meetings {

// The meeting with every answer, and what the actor may change. Owners, user IDs and Discord IDs are not part of it.
// Call it in a transaction, so that the parts belong together. Throws MeetingRefusal (404) when the actor may not see
// the meeting, portus::JsonError for a damaged row, and persistence::DatabaseError.
[[nodiscard]] portus::Json meeting_view(persistence::SqlSession& session, const std::string& id,
	const MeetingActor& actor);

}
