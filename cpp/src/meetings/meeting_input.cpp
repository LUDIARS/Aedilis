#include "meetings/meeting_input.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <set>
#include <string_view>

#include "meetings/body_fields.hpp"
#include "meetings/meeting_refusal.hpp"
#include "portus/text.hpp"
#include "portus/util.hpp"

namespace aedilis::meetings {

namespace {

constexpr std::size_t kMaxSlots = 100;
constexpr std::size_t kMaxVenues = 30;
constexpr std::size_t kMaxBusyTimes = 200;
constexpr std::int64_t kMaxRangeMs = 31LL * 24 * 60 * 60 * 1000;

constexpr std::size_t kMaxTimeLength = 40;
constexpr std::size_t kMaxVenueNameLength = 100;
constexpr std::size_t kMaxFacilityIdLength = 200;
constexpr std::size_t kMaxTitleLength = 150;
constexpr std::size_t kMaxDescriptionLength = 3000;
constexpr std::size_t kMaxOrganizerNameLength = 80;

// A date without a time has no offset to write down, so a time is required too.
std::optional<std::int64_t> parse_zoned_time(const std::string& text) {
	if (!text.contains('T')) return std::nullopt;
	return portus::parse_iso8601_ms(text);
}

TimeRange read_range(const portus::Json& value) {
	const portus::Json& range = require_object(value);
	const std::string start_text = read_text(range.at("startAt"), kMaxTimeLength, TextRule::Required);
	const std::string end_text = read_text(range.at("endAt"), kMaxTimeLength, TextRule::Required);
	const std::optional<std::int64_t> start = parse_zoned_time(start_text);
	const std::optional<std::int64_t> end = parse_zoned_time(end_text);
	if (!start || !end || *start >= *end || *end - *start > kMaxRangeMs) {
		throw MeetingRefusal(400, "開始・終了日時を確認してください");
	}
	return {portus::iso_time(*start), portus::iso_time(*end)};
}

MeetingVenue read_venue(const portus::Json& value) {
	const portus::Json& item = require_object(value);
	const portus::Json& busy = item.at("busy");
	if (!busy.is_array() || busy.items().size() > kMaxBusyTimes) {
		throw MeetingRefusal(400, "会場の予定が多すぎます");
	}
	MeetingVenue venue;
	venue.name = read_text(item.at("name"), kMaxVenueNameLength, TextRule::Required);
	for (const portus::Json& time : busy.items()) venue.busy.push_back(read_range(time));
	if (const portus::Json* const facility_id = item.find("facilityId")) {
		venue.facility_id = read_text(*facility_id, kMaxFacilityIdLength, TextRule::Required);
	}
	return venue;
}

bool is_slot_id(std::string_view text) {
	return std::ranges::all_of(text, [](char c) {
		return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
	});
}

MeetingSlot read_slot(const portus::Json& value, const std::vector<MeetingVenue>& venues) {
	const portus::Json& item = require_object(value);
	MeetingSlot slot;
	slot.id = read_text(item.at("id"), kMaxSlotIdLength, TextRule::Required);
	slot.venue = read_text(item.at("venue"), kMaxVenueNameLength, TextRule::MayBeEmpty);
	if (!is_slot_id(slot.id)) throw MeetingRefusal(400, "候補IDが不正です");
	if (!slot.venue.empty() && !find_venue(venues, slot.venue)) {
		throw MeetingRefusal(400, "候補の会場を登録してください");
	}
	slot.time = read_range(item);
	return slot;
}

template<class Item>
bool has_duplicates(const std::vector<Item>& items, std::string Item::*key) {
	std::set<std::string_view> seen;
	return !std::ranges::all_of(items, [&](const Item& item) { return seen.insert(item.*key).second; });
}

// nullopt when the key is missing; null is not a boolean.
std::optional<bool> read_flag(const portus::Json& body, std::string_view key, const char* refusal) {
	const portus::Json* const value = body.find(key);
	if (!value) return std::nullopt;
	if (!value->is_bool()) throw MeetingRefusal(400, refusal);
	return value->as_bool();
}

}

MeetingInput read_meeting_input(const portus::Json& body) {
	const portus::Json& fields = require_object(body);
	const portus::Json& slots = fields.at("slots");
	const portus::Json& venues = fields.at("venues");
	if (slots.items().empty() || slots.items().size() > kMaxSlots || !venues.is_array()
		|| venues.items().size() > kMaxVenues) {
		throw MeetingRefusal(400, "候補は1〜100件、会場は30件以内です");
	}
	MeetingInput input;
	for (const portus::Json& venue : venues.items()) input.venues.push_back(read_venue(venue));
	if (has_duplicates(input.venues, &MeetingVenue::name)) throw MeetingRefusal(400, "会場名が重複しています");
	for (const portus::Json& slot : slots.items()) input.slots.push_back(read_slot(slot, input.venues));
	if (has_duplicates(input.slots, &MeetingSlot::id)) throw MeetingRefusal(400, "候補IDが重複しています");
	input.is_online_allowed =
		read_flag(fields, "onlineAllowed", "オンライン参加可否を確認してください").value_or(false);
	input.accepts_guests = read_flag(fields, "guestResponses", "ログインなし回答の設定を確認してください");
	input.title = read_text(fields.at("title"), kMaxTitleLength, TextRule::Required);
	input.description = read_text(fields.at("description"), kMaxDescriptionLength, TextRule::MayBeEmpty);
	input.organizer_name = read_text(fields.at("organizerName"), kMaxOrganizerNameLength, TextRule::Required);
	return input;
}

}
