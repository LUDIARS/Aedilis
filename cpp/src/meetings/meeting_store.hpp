#pragma once
// meeting_poll: the meetings (meetings-core.md §3.2 R1, R7, R8, M1, M3–M5). Who may do what is decided elsewhere.
// Every function throws persistence::DatabaseError.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "meetings/meeting_input.hpp"
#include "meetings/meeting_plan.hpp"
#include "persistence/sql_session.hpp"
#include "portus/json.hpp"

namespace aedilis::meetings {

// meeting_poll.state, also sent to the pages.
inline constexpr std::string_view kMeetingOpen = "open";
inline constexpr std::string_view kMeetingFinalized = "finalized";
inline constexpr std::string_view kMeetingCancelled = "cancelled";

struct Meeting {
	std::string id;
	std::string owner_id;	// a meeting identity, never shown to anybody
	std::string title;
	std::string description;
	std::string organizer_name;
	bool is_online_allowed = false;
	bool accepts_guests = false;
	std::string slots_json;
	std::string venues_json;
	std::string state;
	std::optional<std::string> selected_slot;
	std::int64_t revision = 0;

	[[nodiscard]] bool is_cancelled() const noexcept { return state == kMeetingCancelled; }
	// Throw portus::JsonError when the stored text is not JSON.
	[[nodiscard]] std::vector<MeetingSlot> slots() const { return read_slots(parse_stored_json(slots_json)); }
	[[nodiscard]] std::vector<MeetingVenue> venues() const { return read_venues(parse_stored_json(venues_json)); }
};

[[nodiscard]] std::optional<Meeting> find_meeting(persistence::SqlSession& session, std::string_view id);
// Throws MeetingRefusal (404) when there is none.
[[nodiscard]] Meeting require_meeting(persistence::SqlSession& session, std::string_view id);

// Store a new, open meeting. Returns its ID.
[[nodiscard]] std::string insert_meeting(persistence::SqlSession& session, std::string_view owner_id,
	const MeetingInput& input, std::int64_t now_ms);

// Replace the plan and open the meeting again, so that a final choice never outlives a change. Without
// input.accepts_guests the meeting accepts no guests.
void replace_plan(persistence::SqlSession& session, std::string_view id, const MeetingInput& input,
	std::int64_t now_ms);

void store_final_slot(persistence::SqlSession& session, std::string_view id, std::string_view slot_id,
	std::int64_t now_ms);
void store_cancellation(persistence::SqlSession& session, std::string_view id, std::int64_t now_ms);

// Meetings the identity holds or has answered, the latest change first, at most 100: {id, title, state, updated_at}.
[[nodiscard]] std::vector<portus::Json> list_meetings_of(persistence::SqlSession& session,
	std::string_view identity_id);

struct MeetingOwner {
	std::string meeting_id;
	std::string owner_id;
};

// The 200 meetings that changed last, the latest first.
[[nodiscard]] std::vector<MeetingOwner> list_recent_meetings(persistence::SqlSession& session);

}
