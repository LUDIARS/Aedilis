// Whose account hosts (meet.md §3.2, §9.4-9).
#include "meet/organizer_store.hpp"

#include <optional>

#include "booking_access/audience.hpp"
#include "support/meeting_tables.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::meet;
using aedilis::booking_access::BookingGroup;
using aedilis::booking_access::GroupKind;
using aedilis::booking_access::Visibility;
using aedilis::testing::MeetingTables;

}

AEDILIS_TEST(organizers_are_saved_and_replaced) {
	MeetingTables tables;
	CHECK(!find_main_organizer(tables));
	CHECK(!is_any_organizer(tables, "owner"));
	save_main_organizer(tables, "admin");
	save_main_organizer(tables, "other-admin");
	save_organization_organizer(tables, "org-1", "owner", 1);
	CHECK(find_main_organizer(tables) == "other-admin");
	CHECK(find_organization_organizer(tables, "org-1") == "owner");
	CHECK(!find_organization_organizer(tables, "org-2"));
	CHECK(is_any_organizer(tables, "other-admin"));
	CHECK(is_any_organizer(tables, "owner"));
	CHECK(!is_any_organizer(tables, "admin"));
}

AEDILIS_TEST(an_organization_hosts_its_own_meetings) {
	MeetingTables tables;
	save_main_organizer(tables, "admin");
	save_organization_organizer(tables, "org-1", "owner", 1);
	tables.booking.rows.audiences["org-poll"] =
		{Visibility::Internal, BookingGroup{GroupKind::Organization, "org-1", "GLab"}};
	tables.booking.rows.audiences["other-org-poll"] =
		{Visibility::Internal, BookingGroup{GroupKind::Organization, "org-2", "Other"}};
	tables.booking.rows.audiences["team-poll"] = {Visibility::Internal, BookingGroup{GroupKind::Team, "org-1", "Team"}};
	CHECK(choose_meeting_organizer(tables, "org-poll") == "owner");
	CHECK(choose_meeting_organizer(tables, "other-org-poll") == "admin");
	CHECK(choose_meeting_organizer(tables, "team-poll") == "admin");
	CHECK(choose_meeting_organizer(tables, "public-poll") == "admin");
	CHECK(choose_organizer(tables, std::nullopt) == "admin");
}
