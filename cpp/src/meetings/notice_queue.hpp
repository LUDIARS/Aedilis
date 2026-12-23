#pragma once
// Queueing a Discord notice for the people a change of a meeting concerns (enqueue in repository.ts).
// notice_delivery.hpp sends them.
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "meetings/meeting_actor.hpp"
#include "persistence/sql_session.hpp"

namespace aedilis::meetings {

enum class MeetingEvent {
	ResponseAdded,
	ResponseChanged,
	ResponseDeleted,
	MeetingChanged,
	MeetingFinalized,
	MeetingCancelled,
};

// "response_added" and so on: meeting_outbox.event, also sent to the pages.
[[nodiscard]] std::string_view to_text(MeetingEvent event) noexcept;

// One pending notice for each user among the owners who asked for notices. The actor gets none, and neither do
// identities without a Cernere user. Call it in the transaction of the change. Throws persistence::DatabaseError.
void queue_notices(persistence::SqlSession& session, std::string_view meeting_id, MeetingEvent event,
	const std::vector<std::string>& owner_ids, const MeetingActor& actor, std::int64_t now_ms);

}
