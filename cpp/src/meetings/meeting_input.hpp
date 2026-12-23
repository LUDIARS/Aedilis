#pragma once
// What the body of POST /api/meetings and PATCH /api/meetings/{id} proposes (meetingInput; meetings-core.md §7.1).
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "meetings/meeting_plan.hpp"
#include "portus/json.hpp"

namespace aedilis::meetings {

inline constexpr std::size_t kMaxSlotIdLength = 64;

struct MeetingInput {
	std::string title;
	std::string description;
	std::string organizer_name;
	bool is_online_allowed = false;
	std::optional<bool> accepts_guests;	// absent keeps the current setting
	std::vector<MeetingSlot> slots;		// 1 to 100, with different IDs
	std::vector<MeetingVenue> venues;	// at most 30, with different names
};

// Throws MeetingRefusal (400) for the first problem in Node's order, which decides the sentence the person sees.
// Keys that are not listed above are ignored.
[[nodiscard]] MeetingInput read_meeting_input(const portus::Json& body);

}
