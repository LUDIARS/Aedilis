#pragma once
// The checks before a meeting or an answer is read or changed (requireOwner, requireRevision, requireReadable in
// repository.ts). Each throws MeetingRefusal.
#include <cstdint>
#include <string>
#include <string_view>

#include "meetings/meeting_actor.hpp"
#include "meetings/meeting_store.hpp"
#include "persistence/sql_session.hpp"

namespace aedilis::meetings {

// 403 unless the actor owns the meeting or answer.
void require_owner(const MeetingActor& actor, std::string_view owner_id);

// 409 when somebody changed it since the caller read it.
void require_revision(std::int64_t actual, std::int64_t expected);

// 409 for a cancelled meeting.
void require_not_cancelled(const Meeting& meeting);

// Whether the actor may see the meeting, given who holds it. Throws persistence::DatabaseError.
[[nodiscard]] bool can_read_meeting(persistence::SqlSession& session, const MeetingActor& actor,
	const std::string& meeting_id, std::string_view owner_id);

// 404 for a meeting that does not exist and for one that the actor may not see, so that nobody learns of it.
void require_readable(persistence::SqlSession& session, const MeetingActor& actor, const std::string& meeting_id);

}
