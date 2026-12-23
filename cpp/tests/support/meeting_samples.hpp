#pragma once
// A public meeting with two candidates in one hand-typed venue, an answer to it, and the people around it.
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "booking_access/audience.hpp"
#include "meetings/meeting_actor.hpp"
#include "portus/json.hpp"

namespace aedilis::testing {

// One hour from the full hour of 2028-10-01, UTC.
[[nodiscard]] inline portus::Json hour_body(std::string_view start_hour, std::string_view end_hour) {
	const auto at = [](std::string_view hour) { return "2028-10-01T" + std::string(hour) + ":00:00.000Z"; };
	return portus::Json::object({{"startAt", at(start_hour)}, {"endAt", at(end_hour)}});
}

[[nodiscard]] inline portus::Json slot_body(std::string_view id, std::string_view start_hour,
	std::string_view end_hour, std::string_view venue = "Room") {
	portus::Json slot = hour_body(start_hour, end_hour);
	slot.set("id", id);
	slot.set("venue", venue);
	return slot;
}

// The body of POST /api/meetings: "slot-a" from 01 to 02 and "slot-b" from 03 to 04.
[[nodiscard]] inline portus::Json meeting_body() {
	using portus::Json;
	return Json::object({
		{"title", "Review"},
		{"description", "Monthly review"},
		{"organizerName", "Host"},
		{"slots", Json::array({slot_body("slot-a", "01", "02"), slot_body("slot-b", "03", "04")})},
		{"venues", Json::array({Json::object({{"name", "Room"}, {"busy", Json::array()}})})},
	});
}

// meeting_body with one member changed.
[[nodiscard]] inline portus::Json meeting_body_with(std::string key, portus::Json value) {
	portus::Json body = meeting_body();
	body.set(std::move(key), std::move(value));
	return body;
}

// The facility "room" of the master as the meeting's venue "Meeting room" for "slot-a".
[[nodiscard]] inline portus::Json facility_meeting_body() {
	using portus::Json;
	Json body = meeting_body();
	body.set("slots", Json::array({slot_body("slot-a", "01", "02", "Meeting room"), slot_body("slot-b", "03", "04", "")}));
	body.set("venues", Json::array({Json::object(
		{{"name", "Meeting room"}, {"busy", Json::array()}, {"facilityId", "room"}})}));
	return body;
}

// The body of POST /api/meetings/{id}/responses for the first version of the meeting.
[[nodiscard]] inline portus::Json answer_body(std::string_view name = "Guest") {
	using portus::Json;
	return Json::object({
		{"name", name},
		{"comment", ""},
		{"topic", ""},
		{"answers", Json::object({{"slot-a", "yes"}, {"slot-b", "maybe"}})},
		{"meetingRevision", 1},
	});
}

[[nodiscard]] inline meetings::MeetingActor user_actor(std::string identity_id, std::string user_id) {
	meetings::MeetingActor actor;
	actor.identities.push_back({.id = std::move(identity_id), .user_id = user_id});
	actor.principal.user_id = std::move(user_id);
	return actor;
}

[[nodiscard]] inline meetings::MeetingActor guest_actor(std::string identity_id) {
	meetings::MeetingActor actor;
	actor.identities.push_back({.id = std::move(identity_id)});
	return actor;
}

[[nodiscard]] inline booking_access::BookingAudience audience_of(booking_access::Visibility visibility) {
	return {visibility, std::nullopt};
}

}
