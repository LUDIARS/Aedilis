// The facility reservation behind a finalized meeting (test/meeting-facility-reservation.test.ts).
#include "meetings/facility_booking.hpp"

#include <string>

#include "support/meeting_case.hpp"
#include "support/refusal.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using aedilis::booking_access::Visibility;
using aedilis::reservation::Reservation;

constexpr std::int64_t kSlotStart = 1'853'974'800'000;	// 2028-10-01T01:00:00Z
constexpr std::int64_t kHour = 3'600'000;

// The reservation linked to the meeting.
const Reservation& linked(const MeetingCase& one) {
	return one.tables.booking.stored(one.tables.rows.reservations.at(one.id));
}

void occupy(MeetingCase& one) {
	Reservation other;
	other.id = "other";
	other.facility_id = "room";
	other.owner_user_id = "somebody";
	other.time = {kSlotStart + kHour / 2, kSlotStart + 2 * kHour};
	other.state = std::string(aedilis::reservation::kConfirmed);
	one.tables.booking.rows.reservations.push_back(std::move(other));
}

}

AEDILIS_TEST(finalizing_reserves_the_facility_for_the_organizer) {
	MeetingCase one(facility_meeting_body(), Visibility::Private, false);
	one.finalize("slot-a", 1, one.host);
	CHECK(linked(one).facility_id == "room");
	CHECK(linked(one).owner_user_id == "cernere-host");
	CHECK(linked(one).time == (aedilis::reservation::TimeSpan{kSlotStart, kSlotStart + kHour}));
	CHECK(linked(one).purpose == "Review");
	CHECK(linked(one).state == "confirmed");
	CHECK(one.tables.booking.rows.audiences.at(linked(one).id).visibility == Visibility::Private);
}

AEDILIS_TEST(a_change_releases_the_facility) {
	MeetingCase one(facility_meeting_body());
	one.finalize("slot-a", 1, one.host);
	one.change(facility_meeting_body(), 2, one.host);
	CHECK(linked(one).state == "cancelled");
	occupy(one);
	CHECK(refusal_of([&] { one.finalize("slot-a", 3, one.host); }) == "409 その施設は既に予約されています");
	CHECK(one.tables.meeting().state == "open");
	CHECK(one.tables.meeting().revision == 3);
}

AEDILIS_TEST(the_own_reservation_is_no_conflict) {
	MeetingCase one(facility_meeting_body());
	one.finalize("slot-a", 1, one.host);
	const std::string first = linked(one).id;
	one.finalize("slot-a", 2, one.host);
	CHECK(one.tables.booking.stored(first).state == "cancelled");
	CHECK(linked(one).id != first);
	CHECK(linked(one).state == "confirmed");
	// A slot without the facility only gives it back.
	one.finalize("slot-b", 3, one.host);
	CHECK(linked(one).state == "cancelled");
	CHECK(one.tables.booking.rows.reservations.size() == 2);
}

AEDILIS_TEST(facilities_with_overlaps_are_never_occupied) {
	MeetingCase one(facility_meeting_body());
	one.tables.booking.rows.facilities.at("room").cached.allows_overlap = true;
	occupy(one);
	one.finalize("slot-a", 1, one.host);
	CHECK(linked(one).state == "confirmed");
}

AEDILIS_TEST(only_a_user_reserves_a_known_facility) {
	MeetingCase one(facility_meeting_body());
	CHECK(refusal_of([&] { one.finalize("slot-a", 1, guest_actor("host")); })
		== "401 施設の予約にはログインしてください");
	one.tables.booking.rows.facilities.clear();
	CHECK(refusal_of([&] { one.finalize("slot-a", 1, one.host); })
		== "409 施設一覧を更新して会場を選び直してください");
	CHECK(one.tables.booking.rows.reservations.empty());
}

AEDILIS_TEST(a_reservation_lasts_at_least_a_minute) {
	portus::Json body = facility_meeting_body();
	portus::Json slot = slot_body("slot-a", "01", "02", "Meeting room");
	slot.set("endAt", "2028-10-01T01:00:59Z");
	body.set("slots", portus::Json::array({slot}));
	MeetingCase one(body);
	CHECK(refusal_of([&] { one.finalize("slot-a", 1, one.host); }) == "400 予約は1分以上にしてください");
}
