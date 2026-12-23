#pragma once
// What a participant does with their answer (saveResponse and deleteResponse in repository.ts; meetings-core.md §3.3).
// Call these in a transaction. They throw MeetingRefusal for a request that is not possible and
// persistence::DatabaseError.
#include <cstddef>
#include <cstdint>
#include <string>

#include "meetings/meeting_actor.hpp"
#include "meetings/response_input.hpp"
#include "persistence/sql_session.hpp"

namespace aedilis::meetings {

inline constexpr std::size_t kMaxResponses = 500;

// The first answer of the actor to the version of the meeting they have seen.
void add_response(persistence::SqlSession& session, const std::string& meeting_id, const ResponseInput& input,
	std::int64_t meeting_revision, const MeetingActor& actor, std::int64_t now_ms);

struct ResponseVersion {
	std::string id;
	std::int64_t revision = 0;	// the version the actor has seen
};

void change_response(persistence::SqlSession& session, const std::string& meeting_id, const ResponseVersion& response,
	const ResponseInput& input, std::int64_t meeting_revision, const MeetingActor& actor, std::int64_t now_ms);

// Also possible after the meeting has been finalized or cancelled.
void delete_response(persistence::SqlSession& session, const std::string& meeting_id,
	const ResponseVersion& response, const MeetingActor& actor, std::int64_t now_ms);

}
