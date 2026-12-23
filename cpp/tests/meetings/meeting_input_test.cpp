// What a new or changed meeting may contain (meetingInput in validation.ts; meetings-core.md §7.1, §9).
#include "meetings/meeting_input.hpp"

#include <string>
#include <utility>

#include "support/meeting_samples.hpp"
#include "support/refusal.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::meetings;
using aedilis::testing::meeting_body;
using aedilis::testing::meeting_body_with;
using aedilis::testing::slot_body;
using portus::Json;

std::string refusal(const Json& body) {
	return aedilis::testing::refusal_of([&body] { return read_meeting_input(body); });
}

Json slots(Json slot) {
	return meeting_body_with("slots", Json::array({std::move(slot)}));
}

Json slot_with(std::string key, Json value) {
	Json slot = slot_body("slot-a", "01", "02");
	slot.set(std::move(key), std::move(value));
	return slot;
}

Json venue(std::string_view name, Json busy = Json::array()) {
	return Json::object({{"name", name}, {"busy", std::move(busy)}});
}

Json repeated(const Json& item, int count) {
	Json items = Json::array();
	for (int i = 0; i < count; ++i) items.push_back(item);
	return items;
}

}

AEDILIS_TEST(a_complete_meeting_is_accepted) {
	const MeetingInput input = read_meeting_input(meeting_body());
	CHECK(input.title == "Review");
	CHECK(input.description == "Monthly review");
	CHECK(input.organizer_name == "Host");
	CHECK(!input.is_online_allowed);
	CHECK(!input.accepts_guests);
	CHECK(input.slots.size() == 2);
	CHECK(input.slots.front() == (MeetingSlot{"slot-a", "Room", {"2028-10-01T01:00:00.000Z", "2028-10-01T02:00:00.000Z"}}));
	CHECK(input.venues == (std::vector<MeetingVenue>{{.name = "Room"}}));
}

AEDILIS_TEST(times_are_stored_in_utc) {
	const MeetingInput input = read_meeting_input(slots(slot_with("startAt", "2028-10-01T10:30+09:00")));
	CHECK(input.slots.front().time.start_at == "2028-10-01T01:30:00.000Z");
}

AEDILIS_TEST(times_need_an_offset_and_an_order) {
	constexpr const char* kRefusal = "400 開始・終了日時を確認してください";
	for (const char* const start : {"2028-10-01T01:00", "2028-10-01", "soon", "2028-10-01T02:00:00Z",
			"2028-10-01T03:00:00Z", "2028-08-31T01:59:59.999Z"}) {
		CHECK(refusal(slots(slot_with("startAt", start))) == kRefusal);
	}
	// Exactly 31 days.
	CHECK(refusal(slots(slot_with("startAt", "2028-08-31T02:00:00Z"))).empty());
}

AEDILIS_TEST(the_number_of_slots_and_venues_is_limited) {
	constexpr const char* kRefusal = "400 候補は1〜100件、会場は30件以内です";
	CHECK(refusal(meeting_body_with("slots", Json::array())) == kRefusal);
	CHECK(refusal(meeting_body_with("slots", Json())) == kRefusal);
	CHECK(refusal(meeting_body_with("slots", repeated(slot_body("x", "01", "02"), 101))) == kRefusal);
	CHECK(refusal(meeting_body_with("venues", Json())) == kRefusal);
	CHECK(refusal(meeting_body_with("venues", repeated(venue("Room"), 31))) == kRefusal);
	CHECK(refusal(meeting_body_with("venues", Json::array({venue("Room", repeated(Json(), 201))})))
		== "400 会場の予定が多すぎます");
}

AEDILIS_TEST(slots_need_a_plain_id_and_a_known_venue) {
	CHECK(refusal(slots(slot_with("id", "slot a"))) == "400 候補IDが不正です");
	CHECK(refusal(slots(slot_with("id", std::string(65, 'x')))) == "400 文字数・必須項目を確認してください（最大64文字）");
	CHECK(refusal(slots(slot_with("venue", "Hall"))) == "400 候補の会場を登録してください");
	CHECK(refusal(slots(slot_with("venue", ""))).empty());
	CHECK(refusal(slots("slot-a")) == "400 入力形式が不正です");
}

AEDILIS_TEST(names_of_venues_and_ids_of_slots_are_different) {
	CHECK(refusal(meeting_body_with("venues", repeated(venue("Room"), 2))) == "400 会場名が重複しています");
	CHECK(refusal(meeting_body_with("slots", repeated(slot_body("slot-a", "01", "02"), 2)))
		== "400 候補IDが重複しています");
}

AEDILIS_TEST(switches_are_booleans_or_missing) {
	CHECK(read_meeting_input(meeting_body_with("onlineAllowed", true)).is_online_allowed);
	CHECK(read_meeting_input(meeting_body_with("guestResponses", false)).accepts_guests == false);
	CHECK(refusal(meeting_body_with("onlineAllowed", "yes")) == "400 オンライン参加可否を確認してください");
	CHECK(refusal(meeting_body_with("guestResponses", Json())) == "400 ログインなし回答の設定を確認してください");
}

AEDILIS_TEST(a_venue_may_name_a_facility) {
	Json facility = venue("Room");
	facility.set("facilityId", "room");
	CHECK(read_meeting_input(meeting_body_with("venues", Json::array({facility}))).venues.front().facility_id == "room");
	facility.set("facilityId", Json());
	CHECK(refusal(meeting_body_with("venues", Json::array({facility})))
		== "400 文字数・必須項目を確認してください（最大200文字）");
}

// The first problem decides the sentence, so a page always explains the same one.
AEDILIS_TEST(the_plan_is_checked_before_the_texts) {
	Json body = slots(slot_with("id", "slot a"));
	body.set("title", "");
	CHECK(refusal(body) == "400 候補IDが不正です");
	CHECK(refusal(meeting_body_with("title", "")) == "400 文字数・必須項目を確認してください（最大150文字）");
	CHECK(refusal(meeting_body_with("organizerName", " ")) == "400 文字数・必須項目を確認してください（最大80文字）");
	CHECK(refusal(meeting_body_with("description", std::string(3001, 'x')))
		== "400 文字数・必須項目を確認してください（最大3000文字）");
}
