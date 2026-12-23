// A meeting as its page shows it (test/meetings.test.ts, test/discord-respondent.test.ts).
#include "meetings/meeting_view.hpp"

#include <string>

#include "support/meeting_case.hpp"
#include "support/refusal.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using aedilis::booking_access::Visibility;
using portus::Json;

}

AEDILIS_TEST(a_view_has_nodes_members_in_their_order) {
	MeetingCase one;
	Json expected = Json::object({
		{"visibility", "public"}, {"group", Json()}, {"id", one.id}, {"title", "Review"},
		{"description", "Monthly review"}, {"organizerName", "Host"}, {"onlineAllowed", false},
		{"guestResponses", true}, {"slots", meeting_body().at("slots")}, {"venues", meeting_body().at("venues")},
		{"state", "open"}, {"selectedSlot", Json()}, {"revision", 1}, {"canManage", true}, {"glabHandoff", false},
		{"discordRespondent", Json()}, {"responses", Json::array()}});
	CHECK(one.view(one.host).dump() == expected.dump());
}

AEDILIS_TEST(a_view_does_not_name_owners) {
	MeetingCase one;
	one.add_answer(one.participant);
	const std::string seen = one.view(one.stranger).dump();
	for (const char* const secret : {"owner", "cernere-host", "participant"}) CHECK(!seen.contains(secret));
	CHECK(seen.contains(R"("canManage":false)"));
	CHECK(seen.contains(R"("canEdit":false)"));
	const Json own = one.view(one.participant);
	CHECK(own.at("responses").items().at(0).at("canEdit").as_bool());
	CHECK(own.at("responses").items().at(0).at("answers").dump() == R"({"slot-a":"yes","slot-b":"maybe"})");
	CHECK(!own.at("canManage").as_bool());
}

AEDILIS_TEST(a_view_names_the_discord_participant_to_themselves) {
	MeetingCase one;
	aedilis::meetings::MeetingActor guest = guest_actor("participant");
	guest.discord_name = "Discord member";
	CHECK(one.view(guest).at("discordRespondent").dump() == R"({"displayName":"Discord member"})");
	CHECK(one.view(one.host).at("discordRespondent").is_null());
}

AEDILIS_TEST(a_private_meeting_does_not_exist_for_others) {
	MeetingCase one(meeting_body(), Visibility::Private, false);
	CHECK(one.view(one.host).at("visibility").as_string() == "private");
	CHECK(refusal_of([&] { return one.view(one.stranger); }) == "404 会議が見つかりません");
	CHECK(refusal_of([&] { return one.view(user_actor("other", "cr-other")); }) == "404 会議が見つかりません");
	CHECK(refusal_of([&] { return aedilis::meetings::meeting_view(one.tables, "unknown", one.host); })
		== "404 会議が見つかりません");
}
