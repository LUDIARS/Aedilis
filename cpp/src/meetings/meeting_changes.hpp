#pragma once
// What an organizer does with a meeting (create, update, finalize and cancel in repository.ts; meetings-core.md §3.3).
// Call these in a transaction: everything they write belongs together. They throw MeetingRefusal for a request that
// is not possible and persistence::DatabaseError.
#include <cstdint>
#include <string>
#include <string_view>

#include "booking_access/audience.hpp"
#include "meetings/meeting_actor.hpp"
#include "meetings/meeting_input.hpp"
#include "meetings/meeting_store.hpp"
#include "persistence/sql_session.hpp"

namespace aedilis::meetings {

// input.accepts_guests must fit the audience (resolve_guest_setting).

// A new meeting of the actor with its audience. Returns its ID.
[[nodiscard]] std::string create_meeting(persistence::SqlSession& session, const MeetingInput& input,
	const booking_access::BookingAudience& audience, const MeetingActor& actor, std::int64_t now_ms);

// Replace the plan and the audience. The answers to slots that changed are dropped, a reserved facility is released,
// and the meeting is open again. Without input.accepts_guests that setting stays.
void change_meeting(persistence::SqlSession& session, const std::string& id, MeetingInput input,
	const booking_access::BookingAudience& audience, std::int64_t expected_revision, const MeetingActor& actor,
	std::int64_t now_ms);

// Choose the date, and reserve the facility when the venue is one. A finalized meeting can get another date.
void finalize_meeting(persistence::SqlSession& session, const std::string& id, std::string_view slot_id,
	std::int64_t expected_revision, const MeetingActor& actor, std::int64_t now_ms);

void cancel_meeting(persistence::SqlSession& session, const std::string& id, std::int64_t expected_revision,
	const MeetingActor& actor, std::int64_t now_ms);

// cancel_meeting without its checks, for a caller that has made its own.
void carry_out_cancellation(persistence::SqlSession& session, const Meeting& meeting, const MeetingActor& actor,
	std::int64_t now_ms);

}
