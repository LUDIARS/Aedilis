#pragma once
// The facility reservation behind a finalized meeting (facility-reservation.ts; meetings-core.md §3.4).
// Call these in the transaction that changes the meeting. Every function throws persistence::DatabaseError.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "meetings/meeting_actor.hpp"
#include "meetings/meeting_store.hpp"
#include "persistence/sql_session.hpp"

namespace aedilis::meetings {

// The reservation the meeting made last. It may be cancelled.
[[nodiscard]] std::optional<std::string> find_linked_reservation(persistence::SqlSession& session,
	std::string_view meeting_id);

// Cancel the meeting's reservation, if it still counts. The link to it stays.
void release_facility(persistence::SqlSession& session, std::string_view meeting_id, std::int64_t now_ms);

// Reserve the facility of the slot's venue for the actor, in place of the meeting's earlier reservation. A venue
// that is not a facility only releases the earlier one. The reservation gets the audience of the meeting.
// Throws MeetingRefusal: 401 without a login, 409 for an unknown or occupied facility, 400 for less than a minute.
void reserve_facility(persistence::SqlSession& session, const Meeting& meeting, const MeetingSlot& slot,
	const MeetingActor& actor, std::int64_t now_ms);

}
