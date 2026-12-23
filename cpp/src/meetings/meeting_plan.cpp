#include "meetings/meeting_plan.hpp"

#include <algorithm>

#include "http/external_json.hpp"

namespace aedilis::meetings {

namespace {

// Requests of 128 KiB produce less than this, also with longer times and escapes.
constexpr http::JsonLimits kStoredLimits{.max_bytes = 1024 * 1024, .max_values = 65536, .max_depth = 64};

portus::Json range_json(const TimeRange& time) {
	return portus::Json::object({{"startAt", time.start_at}, {"endAt", time.end_at}});
}

TimeRange read_range(const portus::Json& stored) {
	return {stored.at("startAt").as_string(), stored.at("endAt").as_string()};
}

}

portus::Json slot_json(const MeetingSlot& slot) {
	portus::Json out = range_json(slot.time);
	out.set("id", slot.id);
	out.set("venue", slot.venue);
	return out;
}

portus::Json slots_json(const std::vector<MeetingSlot>& slots) {
	portus::Json out = portus::Json::array();
	for (const MeetingSlot& slot : slots) out.push_back(slot_json(slot));
	return out;
}

portus::Json venues_json(const std::vector<MeetingVenue>& venues) {
	portus::Json out = portus::Json::array();
	for (const MeetingVenue& venue : venues) {
		portus::Json busy = portus::Json::array();
		for (const TimeRange& time : venue.busy) busy.push_back(range_json(time));
		portus::Json item = portus::Json::object({{"name", venue.name}, {"busy", std::move(busy)}});
		if (venue.facility_id) item.set("facilityId", *venue.facility_id);
		out.push_back(std::move(item));
	}
	return out;
}

portus::Json parse_stored_json(std::string_view text) {
	return http::parse_external_json(text, kStoredLimits);
}

std::vector<MeetingSlot> read_slots(const portus::Json& stored) {
	std::vector<MeetingSlot> slots;
	slots.reserve(stored.items().size());
	for (const portus::Json& item : stored.items()) {
		slots.push_back({item.at("id").as_string(), item.at("venue").as_string(), read_range(item)});
	}
	return slots;
}

std::vector<MeetingVenue> read_venues(const portus::Json& stored) {
	std::vector<MeetingVenue> venues;
	venues.reserve(stored.items().size());
	for (const portus::Json& item : stored.items()) {
		MeetingVenue venue;
		venue.name = item.at("name").as_string();
		for (const portus::Json& time : item.at("busy").items()) venue.busy.push_back(read_range(time));
		const std::string& facility_id = item.at("facilityId").as_string();
		if (!facility_id.empty()) venue.facility_id = facility_id;
		venues.push_back(std::move(venue));
	}
	return venues;
}

const MeetingSlot* find_slot(const std::vector<MeetingSlot>& slots, std::string_view id) noexcept {
	const auto found = std::ranges::find(slots, id, &MeetingSlot::id);
	return found == slots.end() ? nullptr : &*found;
}

const MeetingVenue* find_venue(const std::vector<MeetingVenue>& venues, std::string_view name) noexcept {
	const auto found = std::ranges::find(venues, name, &MeetingVenue::name);
	return found == venues.end() ? nullptr : &*found;
}

SlotIds unchanged_slots(const std::vector<MeetingSlot>& changed, const std::vector<MeetingSlot>& stored) {
	SlotIds ids;
	for (const MeetingSlot& slot : changed) {
		if (std::ranges::find(stored, slot) != stored.end()) ids.insert(slot.id);
	}
	return ids;
}

portus::Json keep_answers(const portus::Json& answers, const SlotIds& kept) {
	portus::Json out = portus::Json::object();
	for (const auto& [id, answer] : answers.members()) {
		if (kept.contains(id)) out.set(id, answer);
	}
	return out;
}

}
