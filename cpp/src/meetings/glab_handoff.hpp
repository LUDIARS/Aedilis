#pragma once
// Turning the final date of a meeting into an event of GLab (glab-handoff.ts; meetings-session.md §7.10).
// Call these in a transaction. They throw MeetingRefusal, portus::JsonError for a damaged row, and
// persistence::DatabaseError.
#include <cstdint>
#include <string>
#include <string_view>

#include "meetings/meeting_actor.hpp"
#include "persistence/sql_session.hpp"
#include "portus/json.hpp"

namespace aedilis::meetings {

// Finalize the public meeting, if it is not yet, and hand it over to GLab with its facility reservation. Returns the
// snapshot {meetingId, title, description, createdBy, slot, facilityId, reservationId}. GLab may repeat the request:
// it then gets the same snapshot, and 409 for another slot.
[[nodiscard]] portus::Json finalize_for_glab(persistence::SqlSession& session, const std::string& id,
	std::string_view slot_id, std::int64_t expected_revision, const MeetingActor& actor, std::int64_t now_ms);

// Cancel a meeting that GLab holds. Does nothing when it is cancelled already.
void cancel_for_glab(persistence::SqlSession& session, const std::string& id, const MeetingActor& actor,
	std::int64_t now_ms);

}
