// The stored form of times and places, and which answers outlive a change (meetings-core.md §3.6).
#include "meetings/meeting_plan.hpp"

#include <string>
#include <vector>

#include "support/test.hpp"

namespace {

using namespace aedilis::meetings;
using portus::Json;

MeetingSlot slot(std::string id, std::string start_at = "2028-10-01T01:00:00.000Z", std::string venue = "Room") {
	return {std::move(id), std::move(venue), {std::move(start_at), "2028-10-01T02:00:00.000Z"}};
}

}

AEDILIS_TEST(plans_are_stored_with_the_keys_in_nodes_order) {
	CHECK(slots_json({slot("slot-a")}).dump()
		== R"([{"startAt":"2028-10-01T01:00:00.000Z","endAt":"2028-10-01T02:00:00.000Z","id":"slot-a","venue":"Room"}])");
	const MeetingVenue typed{.name = "Room", .busy = {{"a", "b"}}};
	const MeetingVenue facility{.name = "Meeting room", .busy = {}, .facility_id = "room"};
	CHECK(venues_json({typed, facility}).dump()
		== R"([{"name":"Room","busy":[{"startAt":"a","endAt":"b"}]},{"name":"Meeting room","busy":[],"facilityId":"room"}])");
}

AEDILIS_TEST(stored_plans_are_read_back) {
	const std::vector<MeetingSlot> slots = {slot("slot-a"), slot("slot-b", "2028-10-01T01:30:00.000Z", "")};
	CHECK(read_slots(parse_stored_json(slots_json(slots).dump())) == slots);
	const std::vector<MeetingVenue> venues = {
		{.name = "Room", .busy = {{"a", "b"}}}, {.name = "Hall", .busy = {}, .facility_id = "hall"}};
	CHECK(read_venues(parse_stored_json(venues_json(venues).dump())) == venues);
	CHECK(read_slots(Json()).empty());
}

AEDILIS_TEST(times_that_only_touch_do_not_overlap) {
	const TimeRange slot_time{"2028-10-01T01:00:00.000Z", "2028-10-01T02:00:00.000Z"};
	CHECK(slot_time.overlaps({"2028-10-01T01:30:00.000Z", "2028-10-01T02:30:00.000Z"}));
	CHECK(!slot_time.overlaps({"2028-10-01T02:00:00.000Z", "2028-10-01T03:00:00.000Z"}));
	CHECK(!slot_time.overlaps({"2028-10-01T00:00:00.000Z", "2028-10-01T01:00:00.000Z"}));
}

AEDILIS_TEST(only_slots_that_stay_as_they_were_keep_their_answers) {
	const std::vector<MeetingSlot> stored = {slot("same"), slot("moved"), slot("renamed-venue"), slot("gone")};
	const std::vector<MeetingSlot> changed = {slot("same"), slot("moved", "2028-10-01T01:15:00.000Z"),
		slot("renamed-venue", "2028-10-01T01:00:00.000Z", "Hall"), slot("new")};
	const SlotIds kept = unchanged_slots(changed, stored);
	CHECK(kept == (SlotIds{"same"}));
	const Json answers = Json::object({{"same", "yes"}, {"moved", "no"}, {"gone", "maybe"}});
	CHECK(keep_answers(answers, kept).dump() == R"({"same":"yes"})");
}
