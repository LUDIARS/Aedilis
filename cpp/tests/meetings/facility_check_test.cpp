// The facilities a meeting may name (test/meeting-facilities.test.ts).
#include "meetings/facility_check.hpp"

#include <vector>

#include "facility/local_facility_source.hpp"
#include "support/meeting_tables.hpp"
#include "support/refusal.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using aedilis::meetings::MeetingVenue;

aedilis::facility::LocalFacilitySource master() {
	aedilis::facility::Facility room;
	room.id = "room";
	room.name = "Meeting room";
	room.location = "2F";
	room.capacity = 8;
	room.equipment = std::vector<std::string>{"display"};
	return aedilis::facility::LocalFacilitySource({room});
}

}

AEDILIS_TEST(the_public_list_names_facilities_only) {
	CHECK(aedilis::meetings::public_facilities(master()).dump() == R"([{"id":"room","name":"Meeting room"}])");
}

AEDILIS_TEST(facilities_among_the_venues_are_checked_and_cached) {
	MeetingTables tables;
	aedilis::meetings::check_facilities(tables, master(),
		{{.name = "Typed"}, {.name = "Meeting room", .busy = {}, .facility_id = "room"}}, 1);
	CHECK(tables.booking.rows.facilities.size() == 1);
	CHECK(tables.booking.rows.facilities.at("room").cached.display_name == "Meeting room");
}

AEDILIS_TEST(facilities_that_changed_are_refused) {
	MeetingTables tables;
	for (const MeetingVenue& venue : {MeetingVenue{.name = "Meeting room", .busy = {}, .facility_id = "missing"},
			 MeetingVenue{.name = "Spoofed room", .busy = {}, .facility_id = "room"}}) {
		CHECK(refusal_of([&] { aedilis::meetings::check_facilities(tables, master(), {venue}, 1); })
			== "400 施設が変更されています。施設一覧を再読込して選び直してください");
	}
	CHECK(tables.booking.rows.facilities.empty());
}
