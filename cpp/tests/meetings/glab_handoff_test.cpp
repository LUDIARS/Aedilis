// Turning the final date into an event of GLab (test/glab-handoff.test.ts).
#include "meetings/glab_handoff.hpp"

#include <string>

#include "support/meeting_case.hpp"
#include "support/refusal.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using aedilis::booking_access::Visibility;
using portus::Json;

Json hand_over(MeetingCase& one, const aedilis::meetings::MeetingActor& actor, std::string_view slot_id = "slot-a",
	std::int64_t revision = 1) {
	return one.tables.transact([&](aedilis::persistence::SqlSession& session) {
		return aedilis::meetings::finalize_for_glab(session, one.id, slot_id, revision, actor, kMeetingTime);
	});
}

}

AEDILIS_TEST(glab_gets_the_date_and_the_reservation) {
	MeetingCase one(facility_meeting_body());
	const Json snapshot = hand_over(one, one.host);
	CHECK(snapshot.dump() == Json::object({
		{"meetingId", one.id}, {"title", "Review"}, {"description", "Monthly review"}, {"createdBy", "cernere-host"},
		{"slot", facility_meeting_body().at("slots").items().at(0)}, {"facilityId", "room"},
		{"reservationId", one.tables.rows.reservations.at(one.id)}}).dump());
	CHECK(one.tables.meeting().state == "finalized");
	// The same request again, with the version it knew then.
	CHECK(hand_over(one, one.host).dump() == snapshot.dump());
	CHECK(one.tables.booking.rows.reservations.size() == 1);
	CHECK(refusal_of([&] { return hand_over(one, one.host, "slot-b"); })
		== "409 別の日程でGLABの予定に確定済みです");
}

AEDILIS_TEST(glab_takes_over_a_date_that_is_final_already) {
	MeetingCase one;
	one.finalize("slot-a", 1, one.host);
	const Json snapshot = hand_over(one, one.host, "slot-a", 2);
	CHECK(snapshot.at("facilityId").is_null());
	CHECK(snapshot.at("reservationId").is_null());
	CHECK(one.tables.meeting().revision == 2);
}

AEDILIS_TEST(glab_gets_public_meetings_only) {
	MeetingCase one(facility_meeting_body(), Visibility::Private, false);
	CHECK(refusal_of([&] { return hand_over(one, one.host); })
		== "400 GLABの予定へ確定する調査は公開範囲をPublicにしてください");
	CHECK(one.tables.meeting().state == "open");
	CHECK(one.tables.booking.rows.reservations.empty());
}

AEDILIS_TEST(only_the_organizer_hands_over) {
	MeetingCase one;
	CHECK(refusal_of([&] { return hand_over(one, user_actor("other", "cr-other")); })
		== "403 この端末・アカウントには編集権限がありません");
	CHECK(refusal_of([&] { return hand_over(one, guest_actor("host")); }) == "401 ログインしてください");
	CHECK(refusal_of([&] { return hand_over(one, one.host, "slot-a", 2); })
		== "409 別の端末で変更されました。再読込してください");
}

AEDILIS_TEST(a_meeting_at_glab_is_changed_only_through_glab) {
	constexpr const char* kRefusal = "409 GLABの予定に引き継いだ会議です。中止はGLABの予定から行ってください";
	MeetingCase one(facility_meeting_body());
	static_cast<void>(hand_over(one, one.host));
	CHECK(one.view(one.host).at("glabHandoff").as_bool());
	CHECK(refusal_of([&] { one.change(facility_meeting_body(), 2, one.host); }) == kRefusal);
	CHECK(refusal_of([&] { one.cancel(2, one.host); }) == kRefusal);

	const std::string reservation_id = one.tables.rows.reservations.at(one.id);
	for (int i = 0; i < 2; ++i) {	// GLab may repeat it
		aedilis::meetings::cancel_for_glab(one.tables, one.id, one.host, kMeetingTime);
		CHECK(one.tables.meeting().state == "cancelled");
		CHECK(one.tables.meeting().revision == 3);
	}
	CHECK(one.tables.booking.stored(reservation_id).state == "cancelled");
	CHECK(refusal_of([&] { return hand_over(one, one.host); }) == "409 中止済みの会議です");
}

AEDILIS_TEST(glab_cancels_only_what_it_holds) {
	MeetingCase one;
	CHECK(refusal_of([&] {
		aedilis::meetings::cancel_for_glab(one.tables, one.id, one.host, kMeetingTime);
	}) == "409 GLABへの引き継ぎがありません");
	CHECK(one.tables.meeting().state == "open");
}
