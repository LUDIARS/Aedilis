// PATCH and DELETE /api/reservations/:id: the order of their checks and what they store (reservation.md §2.2 R6, R7).
#include <string>
#include <string_view>

#include "reservation/reservation_writes.hpp"
#include "support/reservation_fixture.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::reservation;
using aedilis::booking_access::BookingGroup;
using aedilis::booking_access::GroupKind;
using aedilis::booking_access::Visibility;
using aedilis::testing::BookingRequest;
using aedilis::testing::kHourMs;
using aedilis::testing::kTenOClock;
using aedilis::testing::ReservationFixture;

constexpr std::string_view kConflict = R"({"error":"reservation_conflict","code":"RESERVATION_CONFLICT"})";
constexpr std::string_view kManaged = R"({"error":"manage_reservation_from_meeting"})";
constexpr std::string_view kNotFound = R"({"error":"not_found"})";
constexpr std::string_view kToNoon = R"({"startAt":"2028-01-01T12:00:00Z","endAt":"2028-01-01T13:00:00Z"})";

BookingRequest request_for(std::string method, std::string id, std::string caller, std::string body = {}) {
	return {.method = std::move(method), .target = "/api/reservations/" + id, .body = std::move(body),
		.caller = std::move(caller), .id = id};
}

portus::Reply patch(const ReservationFixture& fixture, std::string body, std::string id = "own",
	std::string caller = "alice") {
	return ReservationFixture::ask(patch_reservation(fixture.services),
		request_for("PATCH", std::move(id), std::move(caller), std::move(body)));
}

portus::Reply remove(const ReservationFixture& fixture, std::string id, std::string caller, bool is_admin = false) {
	BookingRequest request = request_for("DELETE", std::move(id), std::move(caller));
	request.is_admin = is_admin;
	return ReservationFixture::ask(delete_reservation(fixture.services), request);
}

ReservationFixture with_own_booking() {
	ReservationFixture fixture;
	fixture.add("own", "alice");
	return fixture;
}

}

AEDILIS_TEST(change_moves_the_booking) {
	const ReservationFixture fixture = with_own_booking();
	const portus::Reply reply = patch(fixture, std::string(kToNoon));
	CHECK(reply.status == 200);
	CHECK(fixture.tables->stored("own").time == (TimeSpan{kTenOClock + 2 * kHourMs, kTenOClock + 3 * kHourMs}));
	CHECK(fixture.tables->stored("own").purpose == "Meeting");
	CHECK(fixture.tables->stored("own").updated_at > 1);
	CHECK(fixture.tables->stored("own").created_at == 1);
	CHECK(portus::Json::parse(reply.body).at("reservation").at("start_at") == kTenOClock + 2 * kHourMs);
}

AEDILIS_TEST(change_of_the_purpose_keeps_the_rest) {
	ReservationFixture fixture = with_own_booking();
	fixture.tables->rows.audiences["own"] = {Visibility::Private, std::nullopt};
	CHECK(patch(fixture, R"({"purpose":"Revised"})").status == 200);
	CHECK(fixture.tables->stored("own").purpose == "Revised");
	CHECK(fixture.tables->stored("own").time == (TimeSpan{kTenOClock, kTenOClock + kHourMs}));
	CHECK(fixture.tables->rows.audiences.at("own").visibility == Visibility::Private);
	CHECK(patch(fixture, R"({"purpose":null,"visibility":"public"})").status == 200);
	CHECK(fixture.tables->stored("own").purpose == "Revised");
	CHECK(fixture.tables->rows.audiences.at("own").visibility == Visibility::Public);
	CHECK(patch(fixture, R"({"purpose":5})").status == 200);
	CHECK(fixture.tables->stored("own").purpose == "5");
}

AEDILIS_TEST(change_reports_the_first_problem) {
	ReservationFixture fixture = with_own_booking();
	fixture.add("managed", "bob", 1);
	fixture.tables->rows.meetings["managed"] = "meeting-1";
	fixture.add("cancelled", "alice", 2).state = std::string(kCancelled);
	const auto refused = [](const portus::Reply& reply, int status, std::string_view answer) {
		CHECK(reply.status == status);
		CHECK(reply.body == answer);
	};
	refused(patch(fixture, "", "managed"), 409, kManaged);
	refused(patch(fixture, "", "missing"), 404, kNotFound);
	refused(patch(fixture, "", "cancelled"), 404, kNotFound);
	refused(patch(fixture, "", "own", "bob"), 403, R"({"error":"forbidden","code":"owner only"})");
	refused(patch(fixture, ""), 400, R"({"error":"bad_json"})");
	refused(patch(fixture, R"({"visibility":"secret","startAt":null})"), 403, R"({"error":"invalid_booking_audience"})");
	refused(patch(fixture, R"({"startAt":null})"), 400, R"({"error":"bad_request","code":"startAt/endAt invalid"})");
	refused(patch(fixture, R"({"startAt":"2028-01-01T11:00:00Z"})"), 400,
		R"({"error":"bad_request","code":"startAt must precede endAt"})");
}

AEDILIS_TEST(change_is_for_the_owner_and_not_for_an_administrator) {
	const ReservationFixture fixture = with_own_booking();
	BookingRequest request = request_for("PATCH", "own", "admin", R"({"purpose":"x"})");
	request.is_admin = true;
	CHECK(ReservationFixture::ask(patch_reservation(fixture.services), request).status == 403);
	CHECK(fixture.tables->stored("own").purpose == "Meeting");
}

AEDILIS_TEST(change_to_a_taken_time_is_a_conflict) {
	ReservationFixture fixture = with_own_booking();
	fixture.add("taken", "bob", 2);
	const portus::Reply reply = patch(fixture, std::string(kToNoon));
	CHECK(reply.status == 409);
	CHECK(reply.body == kConflict);
	// The booking does not conflict with itself.
	CHECK(patch(fixture, R"({"endAt":"2028-01-01T10:30:00Z"})").status == 200);
}

AEDILIS_TEST(change_without_a_new_time_still_checks_for_conflicts) {
	ReservationFixture fixture = with_own_booking();
	fixture.add("same-time", "bob");
	CHECK(patch(fixture, R"({"purpose":"x"})").status == 409);
	fixture.tables->rows.facilities["room-a"].cached.allows_overlap = true;
	CHECK(patch(fixture, R"({"purpose":"x"})").status == 200);
}

AEDILIS_TEST(change_in_a_facility_that_left_the_master_never_overlaps) {
	ReservationFixture fixture;
	fixture.add("own", "alice").facility_id = "closed";
	fixture.add("taken", "bob", 2).facility_id = "closed";
	fixture.tables->rows.facilities["closed"].cached.allows_overlap = true;
	CHECK(patch(fixture, std::string(kToNoon)).status == 409);
	CHECK(patch(fixture, R"({"endAt":"2028-01-01T10:30:00Z"})").status == 200);
}

AEDILIS_TEST(change_uses_the_booking_as_it_is_in_the_transaction) {
	ReservationFixture cancelled = with_own_booking();
	cancelled.tables->before_transaction = [&cancelled] {
		cancelled.tables->rows.reservations.front().state = std::string(kCancelled);
	};
	const portus::Reply gone = patch(cancelled, R"({"purpose":"x"})");
	CHECK(gone.status == 404);
	CHECK(gone.body == kNotFound);

	ReservationFixture shortened = with_own_booking();
	shortened.tables->before_transaction = [&shortened] {
		shortened.tables->rows.reservations.front().time.end_at = kTenOClock + kHourMs / 4;
	};
	const portus::Reply empty = patch(shortened, R"({"startAt":"2028-01-01T10:30:00Z"})");
	CHECK(empty.status == 400);
	CHECK(empty.body == R"({"error":"bad_request","code":"startAt must precede endAt"})");
}

AEDILIS_TEST(change_of_a_group_booking_needs_the_group) {
	ReservationFixture fixture = with_own_booking();
	fixture.tables->rows.audiences["own"] = {Visibility::Internal, BookingGroup{GroupKind::Team, "project-a", "制作A"}};
	BookingRequest request = request_for("PATCH", "own", "alice", R"({"purpose":"x"})");
	CHECK(ReservationFixture::ask(patch_reservation(fixture.services), request).status == 403);
	request.assertion = ReservationFixture::team_assertion(request);
	CHECK(ReservationFixture::ask(patch_reservation(fixture.services), request).status == 200);
	CHECK(patch(fixture, R"({"visibility":"private","group":null})").status == 200);
	CHECK(!fixture.tables->rows.audiences.at("own").group);
}

AEDILIS_TEST(change_answers_403_when_the_audience_cannot_be_read) {
	const ReservationFixture fixture = with_own_booking();
	fixture.tables->failing_text = "FROM booking_audience";
	CHECK(patch(fixture, R"({"purpose":"x"})").status == 403);
	fixture.tables->failing_text = "FROM reservation";
	CHECK(patch(fixture, R"({"purpose":"x"})").status == 503);
}

AEDILIS_TEST(cancelling_keeps_the_booking_and_its_audience) {
	ReservationFixture fixture = with_own_booking();
	fixture.tables->rows.audiences["own"] = {Visibility::Private, std::nullopt};
	const portus::Reply reply = remove(fixture, "own", "alice");
	CHECK(reply.status == 200);
	const portus::Json view = portus::Json::parse(reply.body).at("reservation");
	CHECK(view.at("state") == "cancelled" && view.at("visibility") == "private" && view.at("owner_user_id") == "alice");
	CHECK(fixture.tables->stored("own").is_cancelled());
	CHECK(fixture.tables->rows.audiences.contains("own"));
	CHECK(remove(fixture, "own", "alice").body == kNotFound);
}

AEDILIS_TEST(cancelling_is_for_the_owner_and_administrators) {
	ReservationFixture fixture = with_own_booking();
	fixture.add("managed", "alice", 1);
	fixture.tables->rows.meetings["managed"] = "meeting-1";
	const portus::Reply refused = remove(fixture, "own", "bob");
	CHECK(refused.status == 403);
	CHECK(refused.body == R"({"error":"forbidden","code":"owner or admin only"})");
	CHECK(!fixture.tables->stored("own").is_cancelled());
	CHECK(remove(fixture, "own", "admin", true).body == R"({"reservation":{"id":"own","state":"cancelled"}})");
	CHECK(remove(fixture, "managed", "alice").body == kManaged);
	CHECK(remove(fixture, "missing", "alice").status == 404);
}
