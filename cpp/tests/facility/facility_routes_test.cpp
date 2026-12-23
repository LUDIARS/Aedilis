// /api/facilities behind its login (reservation.md §2.1).
#include "facility/facility_routes.hpp"

#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "facility/local_facility_source.hpp"
#include "persistence/db_error.hpp"
#include "support/booking_tables.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::facility;
using aedilis::testing::BookingTables;
using portus::Json;

class Fixture {
public:
	Fixture() {
		Facility room;
		room.id = "room-a";
		room.name = "Room A";
		Facility hall = room;
		hall.id = "hall";
		hall.name = "Hall";
		hall.allows_overlap = true;
		services.database = tables;
		services.source = std::make_shared<const LocalFacilitySource>(std::vector<Facility>{room, hall});
	}

	static portus::Reply ask(const aedilis::auth::AuthenticatedHandler& handler, const char* id = "",
		std::string body = {}) {
		portus::RequestContext ctx;
		ctx.params = Json::object({{"id", id}});
		ctx.body = std::move(body);
		return handler(ctx, aedilis::auth::AuthIdentity{});
	}

	std::shared_ptr<BookingTables> tables = std::make_shared<BookingTables>();
	FacilityServices services;
};

}

AEDILIS_TEST(facilities_are_listed_in_the_order_of_the_master) {
	const Fixture fixture;
	const portus::Reply reply = Fixture::ask(list_facilities(fixture.services));
	CHECK(reply.status == 200);
	CHECK(reply.body == R"({"items":[{"id":"room-a","name":"Room A","allowOverlap":false},)"
		R"({"id":"hall","name":"Hall","allowOverlap":true}]})");
	CHECK(fixture.tables->rows.facilities.size() == 2);
}

AEDILIS_TEST(facility_is_answered_by_its_id) {
	const Fixture fixture;
	CHECK(Fixture::ask(get_facility(fixture.services), "hall").body
		== R"({"facility":{"id":"hall","name":"Hall","allowOverlap":true}})");
	const portus::Reply missing = Fixture::ask(get_facility(fixture.services), "missing");
	CHECK(missing.status == 404);
	CHECK(missing.body == R"({"error":"facility_not_found"})");
}

AEDILIS_TEST(facility_overlap_is_switched) {
	const Fixture fixture;
	const auto handler = change_facility_overlap(fixture.services);
	CHECK(Fixture::ask(handler, "room-a", R"({"allowOverlap":true,"other":1})").body
		== R"({"facility":{"id":"room-a","name":"Room A","allowOverlap":true}})");
	CHECK(fixture.tables->rows.facilities.at("room-a").cached.allows_overlap);
	CHECK(Fixture::ask(get_facility(fixture.services), "room-a").body.contains(R"("allowOverlap":true)"));
}

AEDILIS_TEST(facility_overlap_looks_for_the_facility_before_the_body) {
	const Fixture fixture;
	const auto handler = change_facility_overlap(fixture.services);
	CHECK(Fixture::ask(handler, "missing", "not json").status == 404);
	for (const char* const body : {"", "null", "{}", "[true]", "true", R"({"allowOverlap":"true"})",
			R"({"allowOverlap":1})", R"({"allowOverlap":null})"}) {
		const portus::Reply refused = Fixture::ask(handler, "room-a", body);
		CHECK(refused.status == 400);
		CHECK(refused.body == R"({"error":"bad_request","code":"allowOverlap required"})");
	}
	CHECK(fixture.tables->rows.facilities.empty());
}

AEDILIS_TEST(facility_routes_leave_database_failures_to_the_server) {
	const Fixture fixture;
	fixture.tables->failing_text = "facility_cache";
	CHECK_THROWS_MESSAGE(Fixture::ask(list_facilities(fixture.services)), aedilis::persistence::DatabaseError,
		"Database operation failed");
}

AEDILIS_TEST(facility_is_not_synced_for_a_request_that_has_ended) {
	Fixture fixture;
	fixture.services.assert_active = [](const portus::RequestContext&) { throw std::runtime_error("ended"); };
	CHECK_THROWS_MESSAGE(Fixture::ask(get_facility(fixture.services), "hall"), std::runtime_error, "ended");
	CHECK(fixture.tables->rows.facilities.empty());
}
