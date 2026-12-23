// POST /api/reservations: the order of its checks and what it stores (reservation.md §2.2 R5).
#include <stdexcept>
#include <string>
#include <string_view>

#include "reservation/reservation_writes.hpp"
#include "support/reservation_fixture.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::reservation;
using aedilis::booking_access::Visibility;
using aedilis::testing::BookingRequest;
using aedilis::testing::kHourMs;
using aedilis::testing::kTenOClock;
using aedilis::testing::ReservationFixture;

constexpr std::string_view kConflict = R"({"error":"reservation_conflict","code":"RESERVATION_CONFLICT"})";

// A body for the facility from ten to eleven, with more members before the closing brace.
std::string body_for(std::string_view facility, std::string_view more = {}) {
	return R"({"facilityId":")" + std::string(facility)
		+ R"(","startAt":"2028-01-01T10:00:00Z","endAt":"2028-01-01T11:00:00Z")" + std::string(more) + "}";
}

portus::Reply post(const ReservationFixture& fixture, std::string body, std::string assertion = {}) {
	return ReservationFixture::ask(post_reservation(fixture.services),
		{.method = "POST", .body = std::move(body), .assertion = std::move(assertion)});
}

}

AEDILIS_TEST(booking_is_created_for_the_caller) {
	const ReservationFixture fixture;
	const portus::Reply reply = post(fixture,
		body_for("room-a", R"(,"purpose":"定例","visibility":"private","ownerUserId":"spoofed","isAdmin":true)"));
	CHECK(reply.status == 201);
	CHECK(fixture.tables->rows.reservations.size() == 1);
	const portus::Json view = portus::Json::parse(reply.body).at("reservation");
	const Reservation& stored = fixture.tables->stored(view.at("id").as_string());
	CHECK(stored.facility_id == "room-a" && stored.owner_user_id == "alice");
	CHECK(stored.time == (TimeSpan{kTenOClock, kTenOClock + kHourMs}));
	CHECK(stored.purpose == "定例" && stored.state == kConfirmed);
	CHECK(stored.created_at == stored.updated_at);
	CHECK(fixture.tables->rows.audiences.at(stored.id).visibility == Visibility::Private);
	CHECK(view.at("owner_user_id") == "alice");
	CHECK(view.at("visibility") == "private");
	CHECK(view.at("facility_name") == "Room A");
}

AEDILIS_TEST(booking_reports_the_first_problem) {
	const ReservationFixture fixture;
	const auto refused = [&fixture](std::string body, int status, std::string_view answer) {
		const portus::Reply reply = post(fixture, std::move(body));
		CHECK(reply.status == status);
		CHECK(reply.body == answer);
	};
	refused("", 400, R"({"error":"bad_json"})");
	refused("null", 400, R"({"error":"bad_json"})");
	refused(R"({"visibility":"secret"})", 403, R"({"error":"invalid_booking_audience"})");
	refused(R"({"visibility":"internal"})", 403, R"({"error":"invalid_booking_audience"})");
	refused("{}", 400, R"({"error":"bad_request","code":"facilityId required"})");
	refused(R"({"facilityId":"missing"})", 400, R"({"error":"bad_request","code":"startAt/endAt invalid"})");
	refused(body_for("missing"), 404, R"({"error":"facility_not_found"})");
	CHECK(fixture.tables->rows.facilities.empty());
	// The assertion is checked after the body and before the audience.
	CHECK(post(fixture, "", "broken").status == 400);
	CHECK(post(fixture, R"({"visibility":"secret"})", "broken").status == 503);
}

AEDILIS_TEST(booking_of_a_taken_time_is_a_conflict) {
	ReservationFixture fixture;
	fixture.add("taken", "bob");
	const portus::Reply reply = post(fixture, body_for("room-a"));
	CHECK(reply.status == 409);
	CHECK(reply.body == kConflict);
	CHECK(fixture.tables->rows.reservations.size() == 1);
	// The facility was refreshed before the conflict was found.
	CHECK(fixture.tables->rows.facilities.contains("room-a"));
	fixture.tables->rows.reservations.front().state = std::string(kCancelled);
	CHECK(post(fixture, body_for("room-a")).status == 201);
}

AEDILIS_TEST(booking_next_to_another_is_no_conflict) {
	ReservationFixture fixture;
	fixture.add("before", "bob", -1);
	fixture.add("after", "bob", 1);
	CHECK(post(fixture, body_for("room-a")).status == 201);
}

AEDILIS_TEST(booking_may_overlap_where_the_facility_allows_it) {
	const ReservationFixture fixture;
	CHECK(post(fixture, body_for("hall")).status == 201);
	CHECK(post(fixture, body_for("hall")).status == 201);
	// The cached rule counts, not the master's.
	fixture.tables->rows.facilities.at("hall").cached.allows_overlap = false;
	CHECK(post(fixture, body_for("hall")).status == 409);
}

AEDILIS_TEST(booking_that_loses_a_race_is_a_conflict) {
	ReservationFixture fixture;
	fixture.tables->before_transaction = [&fixture] { fixture.add("faster", "bob"); };
	const portus::Reply reply = post(fixture, body_for("room-a"));
	CHECK(reply.status == 409);
	CHECK(reply.body == kConflict);
	CHECK(fixture.tables->rows.reservations.size() == 1);
}

AEDILIS_TEST(booking_for_a_group_takes_its_name_from_the_assertion) {
	const ReservationFixture fixture;
	BookingRequest request{.method = "POST", .body = body_for("room-a",
		R"(,"visibility":"internal","group":{"kind":"team","id":"project-a","name":"spoofed"})")};
	request.assertion = ReservationFixture::team_assertion(request);
	const portus::Reply reply = ReservationFixture::ask(post_reservation(fixture.services), request);
	CHECK(reply.status == 201);
	CHECK(reply.body.contains(R"("group":{"kind":"team","id":"project-a","name":"制作A"})"));
	// The assertion covers the exact body.
	request.body += " ";
	CHECK(ReservationFixture::ask(post_reservation(fixture.services), request).status == 503);
	CHECK(fixture.tables->rows.reservations.size() == 1);
}

AEDILIS_TEST(booking_is_not_stored_when_it_cannot_be_finished) {
	ReservationFixture fixture;
	fixture.tables->failing_text = "INSERT INTO booking_audience";
	const portus::Reply failed = post(fixture, body_for("room-a"));
	CHECK(failed.status == 503);
	CHECK(failed.body == R"({"error":"booking_access_unavailable"})");
	CHECK(fixture.tables->rows.reservations.empty());

	fixture.tables->failing_text.clear();
	int checks = 0;
	// The facility refresh still passes; the request ends inside the transaction.
	fixture.services.assert_active = [&checks](const portus::RequestContext&) {
		if (++checks == 2) throw std::runtime_error("ended");
	};
	CHECK(post(fixture, body_for("room-a")).status == 503);
	CHECK(fixture.tables->rows.reservations.empty());
}
