// What an organizer does with a meeting (test/meetings.test.ts, test/meeting-facility-reservation.test.ts).
#include "meetings/meeting_changes.hpp"

#include <string>

#include "persistence/db_error.hpp"
#include "support/meeting_case.hpp"
#include "support/refusal.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using aedilis::booking_access::Visibility;
using portus::Json;

constexpr const char* kNotOwner = "403 この端末・アカウントには編集権限がありません";
constexpr const char* kOutdated = "409 別の端末で変更されました。再読込してください";

// meeting_body without "slot-a" staying the same: it ends later.
Json moved_body() {
	Json slot = slot_body("slot-a", "01", "02");
	slot.set("endAt", "2028-10-01T02:30:00.000Z");
	return meeting_body_with("slots", Json::array({slot, slot_body("slot-b", "03", "04")}));
}

Json busy_body() {
	return meeting_body_with("venues", Json::array({Json::object({{"name", "Room"},
		{"busy", Json::array({Json::object({{"startAt", "2028-10-01T01:30:00Z"}, {"endAt", "2028-10-01T02:30:00Z"}})})}})}));
}

}

AEDILIS_TEST(a_new_meeting_is_open_and_belongs_to_the_first_identity) {
	const MeetingCase one;
	const StoredMeeting& meeting = one.tables.meeting();
	CHECK(meeting.id == one.id);
	CHECK(meeting.owner_id == "host");
	CHECK(meeting.state == "open");
	CHECK(meeting.revision == 1);
	CHECK(one.tables.booking.rows.audiences.at(one.id).visibility == Visibility::Public);
}

AEDILIS_TEST(a_change_drops_the_choices_for_moved_slots) {
	MeetingCase one;
	Json answer = answer_body();
	answer.set("defaultOnline", true);
	answer.set("online", Json::object({{"slot-a", false}}));
	one.add_answer(one.participant, answer);
	CHECK(one.tables.response().is_online_by_default);
	CHECK(one.tables.response().online_json == R"({"slot-a":false})");

	one.change(moved_body(), 1, one.host);
	CHECK(one.tables.response().answers_json == R"({"slot-b":"maybe"})");
	CHECK(one.tables.response().online_json == "{}");
	CHECK(one.tables.response().is_online_by_default);
	CHECK(one.tables.response().revision == 2);
	CHECK(one.tables.meeting().revision == 2);
}

AEDILIS_TEST(a_change_needs_the_latest_version) {
	MeetingCase one;
	one.change(moved_body(), 1, one.host);
	CHECK(refusal_of([&] { one.change(meeting_body(), 1, one.host); }) == kOutdated);
	CHECK(one.tables.meeting().slots_json.contains("02:30"));
}

AEDILIS_TEST(only_the_organizer_changes_a_meeting) {
	MeetingCase one;
	CHECK(refusal_of([&] { one.change(meeting_body(), 1, one.stranger); }) == kNotOwner);
	CHECK(refusal_of([&] { one.finalize("slot-a", 1, one.participant); }) == kNotOwner);
	CHECK(refusal_of([&] { one.cancel(1, one.participant); }) == kNotOwner);
	CHECK(one.tables.meeting().revision == 1);
}

AEDILIS_TEST(a_change_without_the_guest_setting_keeps_it) {
	MeetingCase one;
	one.change(meeting_body(), 1, one.host);
	CHECK(one.tables.meeting().accepts_guests);
	one.change(meeting_body_with("guestResponses", false), 2, one.host);
	CHECK(!one.tables.meeting().accepts_guests);
}

AEDILIS_TEST(a_final_date_does_not_outlive_a_change) {
	MeetingCase one;
	one.finalize("slot-b", 1, one.host);
	CHECK(one.tables.meeting().state == "finalized");
	CHECK(one.tables.meeting().selected_slot == "slot-b");
	// Another date may be chosen without opening the meeting again.
	one.finalize("slot-a", 2, one.host);
	CHECK(one.tables.meeting().selected_slot == "slot-a");
	one.change(meeting_body(), 3, one.host);
	CHECK(one.tables.meeting().state == "open");
	CHECK(!one.tables.meeting().selected_slot);
}

AEDILIS_TEST(a_busy_venue_cannot_be_chosen) {
	MeetingCase one(busy_body());
	CHECK(refusal_of([&] { one.finalize("slot-a", 1, one.host); }) == "409 その会場は予定が重複しています");
	CHECK(one.tables.meeting().state == "open");
	CHECK(refusal_of([&] { one.finalize("unknown", 1, one.host); }) == "400 候補を選択してください");
	one.finalize("slot-b", 1, one.host);
	CHECK(one.tables.meeting().state == "finalized");
}

AEDILIS_TEST(a_cancelled_meeting_stays_cancelled) {
	MeetingCase one;
	one.finalize("slot-a", 1, one.host);
	one.cancel(2, one.host);
	CHECK(one.tables.meeting().state == "cancelled");
	CHECK(!one.tables.meeting().selected_slot);
	CHECK(refusal_of([&] { one.change(meeting_body(), 3, one.host); }) == "409 中止済みの会議です");
	CHECK(refusal_of([&] { one.cancel(3, one.host); }) == "409 中止済みの会議です");
}

AEDILIS_TEST(people_who_answered_are_told_about_changes) {
	MeetingCase one;
	one.tables.rows.identities.push_back({.id = "member", .user_id = "cr-member", .wants_notices = true});
	one.add_answer(one.participant);
	one.add_answer(user_actor("member", "cr-member"), answer_body("Member"));
	one.tables.rows.notices.clear();
	one.finalize("slot-a", 1, one.host);
	one.cancel(2, one.host);
	// The participant has no account to tell.
	CHECK(one.tables.rows.notices.size() == 2);
	CHECK(one.tables.rows.notices.at(0).recipient_id == "member");
	CHECK(one.tables.rows.notices.at(0).event == "meeting_finalized");
	CHECK(one.tables.rows.notices.at(1).event == "meeting_cancelled");
}

AEDILIS_TEST(a_failure_leaves_the_meeting_as_it_was) {
	MeetingCase one;
	one.add_answer(one.participant);
	one.tables.failing_text = "UPDATE meeting_poll";
	bool has_failed = false;
	try {
		one.change(moved_body(), 1, one.host);
	} catch (const aedilis::persistence::DatabaseError&) {
		has_failed = true;
	}
	CHECK(has_failed);
	CHECK(one.tables.response().revision == 1);
	CHECK(one.tables.response().answers_json.contains("slot-a"));
}
