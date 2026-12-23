// The routes of the meetings themselves (test/meeting-create-route.test.ts, test/meeting-participation.test.ts).
#include <string>

#include "support/meeting_fixture.hpp"
#include "support/meeting_samples.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using portus::Json;

Json revised(Json body, int revision) {
	body.set("revision", revision);
	return body;
}

// A service with a meeting of "cr-organizer", who is signed in.
class OrganizerUnderTest {
public:
	explicit OrganizerUnderTest(const Json& body = meeting_body()) : browser(service) {
		browser.log_in("cr-organizer");
		id = browser.create_meeting(body);
	}

	MeetingFixture service;
	MeetingBrowser browser;
	std::string id;
};

}

AEDILIS_TEST(an_organizer_creates_reads_and_changes_a_meeting) {
	OrganizerUnderTest one(meeting_body_with("onlineAllowed", true));
	const std::string path = "/" + one.id;
	const Json created = json_of(one.browser.get(path));
	CHECK(created.at("onlineAllowed").as_bool());
	CHECK(created.at("canManage").as_bool());
	const portus::Reply changed =
		one.browser.send("PATCH", path, revised(meeting_body_with("onlineAllowed", false), 1));
	CHECK(changed.status == 200);
	CHECK(changed.body == R"({"ok":true})");
	const Json seen = json_of(one.browser.get(path));
	CHECK(!seen.at("onlineAllowed").as_bool());
	CHECK(seen.at("venues").dump() == created.at("venues").dump());
	const portus::Reply invalid =
		one.browser.send("PATCH", path, revised(meeting_body_with("onlineAllowed", "yes"), 2));
	CHECK(invalid.status == 400);
	CHECK(error_of(invalid).contains("オンライン"));
}

AEDILIS_TEST(a_guest_does_not_create_meetings) {
	MeetingFixture service;
	MeetingBrowser guest(service);
	static_cast<void>(guest.send("POST", "/session", Json::object()));
	const portus::Reply reply = guest.send("POST", "", meeting_body());
	CHECK(reply.status == 401);
	CHECK(error_of(reply) == "会議の作成にはCernereへの登録・ログインが必要です");
	CHECK(service.tables->rows.meetings.empty());
}

AEDILIS_TEST(the_guest_setting_survives_a_change_that_omits_it) {
	OrganizerUnderTest one(meeting_body_with("guestResponses", true));
	const std::string path = "/" + one.id;
	CHECK(one.browser.send("PATCH", path, revised(meeting_body_with("title", "Renamed"), 1)).status == 200);
	CHECK(one.service.tables->meeting().title == "Renamed");
	CHECK(one.service.tables->meeting().accepts_guests);
	CHECK(one.browser.send("PATCH", path, revised(meeting_body_with("guestResponses", false), 2)).status == 200);
	CHECK(!one.service.tables->meeting().accepts_guests);
}

AEDILIS_TEST(a_private_meeting_accepts_no_guests) {
	MeetingFixture service;
	MeetingBrowser browser(service);
	browser.log_in("cr-organizer");
	Json body = meeting_body_with("guestResponses", true);
	body.set("visibility", "private");
	const portus::Reply reply = browser.send("POST", "", body);
	CHECK(reply.status == 400);
	CHECK(error_of(reply).contains("URL"));
	// The refused request leaves no identity behind.
	CHECK(service.tables->rows.identities.empty());
}

AEDILIS_TEST(a_group_must_be_the_callers) {
	MeetingFixture service;
	MeetingBrowser browser(service);
	browser.log_in("cr-organizer");
	Json body = meeting_body_with("visibility", "internal");
	body.set("group", Json::object({{"kind", "team"}, {"id", "project-a"}}));
	const portus::Reply reply = browser.send("POST", "", body);
	CHECK(reply.status == 403);
	CHECK(error_of(reply) == "公開範囲と所属を確認してください");
}

AEDILIS_TEST(the_facilities_of_a_meeting_are_checked_first) {
	MeetingFixture service;
	Json body = facility_meeting_body();
	body.set("venues", Json::array({Json::object(
		{{"name", "Meeting room"}, {"busy", Json::array()}, {"facilityId", "gone"}})}));
	const portus::Reply reply = service.send({.method = "POST", .body = body.dump()});
	CHECK(reply.status == 400);	// also without a login
	CHECK(error_of(reply).contains("施設"));
}

AEDILIS_TEST(an_organizer_finalizes_and_cancels) {
	OrganizerUnderTest one;
	const std::string path = "/" + one.id;
	CHECK(one.browser.send("POST", path + "/finalize",
		Json::object({{"slotId", "slot-b"}, {"revision", 1}})).status == 200);
	CHECK(json_of(one.browser.get(path)).at("selectedSlot").as_string() == "slot-b");
	const portus::Reply outdated = one.browser.send("DELETE", path, Json::object({{"revision", 1}}));
	CHECK(outdated.status == 409);
	CHECK(one.browser.send("DELETE", path, Json::object({{"revision", 2}})).status == 200);
	CHECK(one.service.tables->meeting().state == "cancelled");
}

AEDILIS_TEST(own_meetings_are_those_held_or_answered) {
	OrganizerUnderTest one;
	const Json mine = json_of(one.browser.get("/mine"));
	CHECK(mine.at("items").items().size() == 1);
	CHECK(mine.at("items").items().at(0).at("id").as_string() == one.id);
	CHECK(mine.at("items").items().at(0).at("title").as_string() == "Review");

	MeetingBrowser member(one.service);
	member.log_in("cr-member");
	CHECK(json_of(member.get("/mine")).dump() == R"({"items":[]})");
	CHECK(member.send("POST", "/" + one.id + "/responses", answer_body("Member")).status == 201);
	CHECK(json_of(member.get("/mine")).at("items").items().size() == 1);
}

AEDILIS_TEST(the_list_leaves_out_what_others_may_not_see) {
	OrganizerUnderTest one;
	Json hidden = meeting_body_with("title", "Hidden");
	hidden.set("visibility", "private");
	static_cast<void>(one.browser.create_meeting(hidden));
	CHECK(json_of(one.browser.get("")).at("items").items().size() == 2);
	const Json seen = json_of(one.service.send({.path = ""}));
	CHECK(seen.at("items").items().size() == 1);
	CHECK(seen.at("items").items().at(0).at("title").as_string() == "Review");
	// A meeting from before audiences: its link works, but only its organizer finds it in the list.
	one.service.tables->booking.rows.audiences.erase(one.id);
	CHECK(json_of(one.service.send({.path = ""})).at("items").items().empty());
	CHECK(one.service.send({.path = "/" + one.id}).status == 200);
	CHECK(json_of(one.browser.get("")).at("items").items().size() == 2);
}
