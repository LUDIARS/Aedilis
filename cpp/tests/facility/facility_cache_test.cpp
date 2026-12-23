// Who decides whether bookings may overlap (test/db.test.ts, reservation.md §7 P12 I4).
#include "facility/facility_cache.hpp"

#include <string>
#include <vector>

#include "persistence/database.hpp"
#include "support/booking_tables.hpp"
#include "support/fake_database.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::facility;
using aedilis::testing::BookingTables;

Facility room(bool allows_overlap) {
	Facility facility;
	facility.id = "room-a";
	facility.name = "Facility room-a";
	facility.allows_overlap = allows_overlap;
	return facility;
}

}

AEDILIS_TEST(cached_facility_is_found_by_its_id) {
	BookingTables tables;
	CHECK(!find_cached_facility(tables, "room-a"));
	CHECK(!sync_facility_cache(tables, "local", room(false), 1));
	CHECK(find_cached_facility(tables, "room-a")->display_name == "Facility room-a");
	CHECK(tables.rows.facilities.at("room-a").source == "local");
	CHECK(tables.rows.facilities.at("room-a").raw_json
		== R"({"id":"room-a","name":"Facility room-a","allowOverlap":false})");
}

AEDILIS_TEST(master_sets_the_overlap_rule_only_for_a_new_facility) {
	BookingTables tables;
	CHECK(sync_facility_cache(tables, "local", room(true), 1));
	CHECK(sync_facility_cache(tables, "local", room(false), 2));
	// The stored copy of the master still shows the master's value.
	CHECK(tables.rows.facilities.at("room-a").raw_json.contains(R"("allowOverlap":false)"));
	set_facility_overlap(tables, "room-a", false);
	CHECK(!sync_facility_cache(tables, "local", room(true), 3));
}

AEDILIS_TEST(overlap_rule_of_an_unknown_facility_is_not_stored) {
	BookingTables tables;
	set_facility_overlap(tables, "no-such-room", true);
	CHECK(tables.rows.facilities.empty());
}

AEDILIS_TEST(facility_cache_update_leaves_the_overlap_rule_out) {
	std::string update;
	std::vector<std::string> values;
	aedilis::persistence::Database database(std::make_shared<aedilis::testing::FakePool>(
		[&](const portus::DbQuery& query, portus::DbResult&) {
			if (!query.sql.starts_with("INSERT INTO facility_cache")) return;
			update = query.sql.substr(query.sql.find("DO UPDATE SET"));
			for (const portus::DbText& value : query.params) values.emplace_back(value.value_or("NULL"));
		}));
	static_cast<void>(sync_facility_cache(database, "local", room(true), 1234));
	CHECK(!update.empty() && !update.contains("allow_overlap"));
	CHECK(values == std::vector<std::string>({"room-a", "Facility room-a", "local", "1",
		R"({"id":"room-a","name":"Facility room-a","allowOverlap":true})", "1234"}));
}
