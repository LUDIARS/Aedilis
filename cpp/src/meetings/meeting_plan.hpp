#pragma once
// The times and places a meeting offers, and their stored JSON (slots_json, venues_json; meetings-core.md §3.6).
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "portus/json.hpp"

namespace aedilis::meetings {

// Both ends in the form of Date.prototype.toISOString. Times are compared as texts, as in Node.
struct TimeRange {
	std::string start_at;
	std::string end_at;

	[[nodiscard]] bool overlaps(const TimeRange& other) const noexcept {
		return start_at < other.end_at && end_at > other.start_at;
	}
	[[nodiscard]] bool operator==(const TimeRange&) const = default;
};

struct MeetingSlot {
	std::string id;
	std::string venue;	// the name of one of the meeting's venues, or ""
	TimeRange time;

	[[nodiscard]] bool operator==(const MeetingSlot&) const = default;
};

struct MeetingVenue {
	std::string name;
	std::vector<TimeRange> busy;
	std::optional<std::string> facility_id;	// absent for a place typed in by hand and in older meetings

	[[nodiscard]] bool operator==(const MeetingVenue&) const = default;
};

// The keys in Node's order: startAt, endAt, id, venue.
[[nodiscard]] portus::Json slot_json(const MeetingSlot& slot);
[[nodiscard]] portus::Json slots_json(const std::vector<MeetingSlot>& slots);
// The keys in Node's order: name, busy, facilityId (only when present).
[[nodiscard]] portus::Json venues_json(const std::vector<MeetingVenue>& venues);

// JSON from the database. Throws portus::JsonError, which is answered like an unreadable request, as in Node.
[[nodiscard]] portus::Json parse_stored_json(std::string_view text);

// The stored arrays. A missing or unexpected value becomes "" or an empty list.
[[nodiscard]] std::vector<MeetingSlot> read_slots(const portus::Json& stored);
[[nodiscard]] std::vector<MeetingVenue> read_venues(const portus::Json& stored);

// nullptr when there is none. The pointers borrow the vectors.
[[nodiscard]] const MeetingSlot* find_slot(const std::vector<MeetingSlot>& slots, std::string_view id) noexcept;
[[nodiscard]] const MeetingVenue* find_venue(const std::vector<MeetingVenue>& venues, std::string_view name) noexcept;

using SlotIds = std::set<std::string, std::less<>>;

// The IDs of the slots that a change leaves exactly as they were. Only answers to these stay valid.
[[nodiscard]] SlotIds unchanged_slots(const std::vector<MeetingSlot>& changed, const std::vector<MeetingSlot>& stored);

// The members of a stored answer object that belong to kept slots.
[[nodiscard]] portus::Json keep_answers(const portus::Json& answers, const SlotIds& kept);

}
