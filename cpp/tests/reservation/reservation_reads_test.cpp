// Which reservations a caller sees (reservation.md §2.2 R1–R4, §9.5).
#include "reservation/reservation_reads.hpp"

#include <stdexcept>
#include <string>
#include <vector>

#include "support/reservation_fixture.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::reservation;
using aedilis::booking_access::BookingGroup;
using aedilis::booking_access::GroupKind;
using aedilis::booking_access::Visibility;
using aedilis::testing::BookingRequest;
using aedilis::testing::ReservationFixture;

using Ids = std::vector<std::string>;

Ids ids_in(const portus::Reply& reply) {
	CHECK(reply.status == 200);
	Ids ids;
	for (const portus::Json& item : portus::Json::parse(reply.body).at("items").items()) {
		ids.push_back(item.at("id").as_string());
	}
	return ids;
}

Ids visible(const ReservationFixture& fixture, const BookingRequest& request) {
	return ids_in(ReservationFixture::ask(list_visible_reservations(fixture.services), request));
}

// One booking per hour: public, alice's private, bob's private, the team's, and one without an audience.
ReservationFixture with_every_audience() {
	ReservationFixture fixture;
	fixture.add("public", "bob", 0);
	fixture.add("own-private", "alice", 1);
	fixture.add("other-private", "bob", 2);
	fixture.add("team", "bob", 3);
	fixture.add("older", "bob", 4);
	auto& audiences = fixture.tables->rows.audiences;
	audiences["public"] = {Visibility::Public, std::nullopt};
	audiences["own-private"] = {Visibility::Private, std::nullopt};
	audiences["other-private"] = {Visibility::Private, std::nullopt};
	audiences["team"] = {Visibility::Internal, BookingGroup{GroupKind::Team, "project-a", "制作A"}};
	return fixture;
}

}

AEDILIS_TEST(reservation_capabilities_are_fixed) {
	const portus::Reply reply = ReservationFixture::ask(&reservation_capabilities, {});
	CHECK(reply.status == 200);
	CHECK(reply.body == R"({"groupContextVersion":1})");
}

AEDILIS_TEST(public_list_shows_only_bookings_made_public) {
	const ReservationFixture fixture = with_every_audience();
	portus::RequestContext ctx;
	const portus::Reply reply = list_public_reservations(fixture.services)(ctx);
	CHECK(ids_in(reply) == Ids({"public"}));
	CHECK(!reply.body.contains("bob") && !reply.body.contains("owner"));
}

AEDILIS_TEST(list_shows_what_the_caller_may_see) {
	const ReservationFixture fixture = with_every_audience();
	BookingRequest request;
	CHECK(visible(fixture, request) == Ids({"public", "own-private", "older"}));
	request.assertion = ReservationFixture::team_assertion(request);
	CHECK(visible(fixture, request) == Ids({"public", "own-private", "team", "older"}));
	fixture.tables->rows.audiences["team"].visibility = Visibility::Private;
	CHECK(visible(fixture, request) == Ids({"public", "own-private", "older"}));
}

AEDILIS_TEST(list_is_filtered_by_facility_and_time) {
	ReservationFixture fixture;
	fixture.add("ten", "bob", 0);
	fixture.add("eleven", "bob", 1);
	fixture.add("twelve", "bob", 2);
	fixture.add("hall", "bob", 1).facility_id = "hall";
	const auto ask = [&fixture](std::string query) {
		return visible(fixture, {.target = "/api/reservations" + query});
	};
	CHECK(ask("?facility=hall") == Ids({"hall"}));
	CHECK(ask("?facility=room-a&facility=hall") == Ids({"ten", "eleven", "twelve"}));
	CHECK(ask("?facility=") == Ids({"ten", "eleven", "hall", "twelve"}));
	CHECK(ask("?facility=room-a&from=2028-01-01T11:00:00Z&to=2028-01-01T12:00:00Z") == Ids({"eleven"}));
	// Without an offset the time is local: 20:00 in Japan is 11:00 UTC.
	CHECK(ask("?facility=room-a&from=2028-01-01T20:00&to=2028-01-01T21:00") == Ids({"eleven"}));
	CHECK(ask("?facility=room-a&from=soon&to=1830333600000") == Ids({"ten", "eleven", "twelve"}));
}

AEDILIS_TEST(own_list_ignores_the_query_and_starts_with_the_latest) {
	ReservationFixture fixture = with_every_audience();
	fixture.add("own-late", "alice", 8);
	fixture.add("own-cancelled", "alice", 9).state = std::string(kCancelled);
	const portus::Reply reply = ReservationFixture::ask(list_own_reservations(fixture.services),
		{.target = "/api/reservations/mine?userId=bob"});
	CHECK(ids_in(reply) == Ids({"own-late", "own-private"}));
}

AEDILIS_TEST(list_refuses_a_broken_assertion_without_details) {
	const ReservationFixture fixture = with_every_audience();
	BookingRequest request;
	request.assertion = ReservationFixture::team_assertion(request);
	request.target = "/api/reservations?facility=hall";
	const portus::Reply reply = ReservationFixture::ask(list_visible_reservations(fixture.services), request);
	CHECK(reply.status == 503);
	CHECK(reply.body == R"({"error":"booking_access_unavailable"})");
}

AEDILIS_TEST(lists_are_not_sent_to_a_request_that_has_ended) {
	ReservationFixture fixture = with_every_audience();
	fixture.services.assert_active = [](const portus::RequestContext&) { throw std::runtime_error("ended"); };
	CHECK(ReservationFixture::ask(list_visible_reservations(fixture.services), {}).status == 503);
	CHECK(ReservationFixture::ask(list_own_reservations(fixture.services), {}).status == 503);
}
