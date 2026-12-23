// The JSON form of a reservation (reservation.md §7 P7).
#include "reservation/reservation_view.hpp"

#include "support/reservation_fixture.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::reservation;

const Reservation kBooking{"one", "room-a", "alice", {60000, 120000}, "定例", "confirmed", 5, 6};

}

AEDILIS_TEST(reservation_json_has_the_keys_of_node_in_order) {
	CHECK(reservation_json(kBooking, {}).dump()
		== R"({"id":"one","facility_id":"room-a","owner_user_id":"alice","start_at":60000,"end_at":120000,)"
		   R"("purpose":"定例","state":"confirmed","created_at":5,"updated_at":6,"visibility":"public","group":null,)"
		   R"("meeting_id":null,"facility_name":null,"owner_display_name":null})");
}

AEDILIS_TEST(public_reservation_json_hides_the_owner) {
	ReservationDetails details;
	details.facility_name = "Room A";
	details.owner_display_name = "Alice";
	CHECK(public_reservation_json(kBooking, details).dump()
		== R"({"id":"one","facility_id":"room-a","start_at":60000,"end_at":120000,"purpose":"定例",)"
		   R"("state":"confirmed","created_at":5,"updated_at":6,"visibility":"public","group":null,)"
		   R"("meeting_id":null,"facility_name":"Room A"})");
}

AEDILIS_TEST(reservation_view_collects_what_other_tables_know) {
	using namespace aedilis::booking_access;
	aedilis::testing::BookingTables tables;
	tables.rows.audiences["one"] = {Visibility::Internal, BookingGroup{GroupKind::Team, "project-a", "制作A"}};
	tables.rows.meetings["one"] = "meeting-1";
	tables.rows.names["alice"] = "Alice";
	tables.rows.facilities["room-a"].cached.display_name = "Room A";
	const portus::Json view = reservation_view(tables, kBooking);
	CHECK(view.at("visibility") == "internal");
	CHECK(view.at("group").dump() == R"({"kind":"team","id":"project-a","name":"制作A"})");
	CHECK(view.at("meeting_id") == "meeting-1");
	CHECK(view.at("facility_name") == "Room A");
	CHECK(view.at("owner_display_name") == "Alice");
}
