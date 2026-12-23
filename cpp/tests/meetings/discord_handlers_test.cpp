// Answering a meeting as a member of the Discord server (test/discord-respondent.test.ts; meetings-session.md §9.10).
#include <functional>
#include <string>

#include "meetings/meeting_cookies.hpp"
#include "support/meeting_fixture.hpp"
#include "support/meeting_samples.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using aedilis::meetings::kDiscordCookie;
using portus::Json;

constexpr const char* kGuild = "123456789012345678";
constexpr const char* kMember = "987654321098765432";
const Json kCode = Json::object({{"code", std::string(43, 'c')}});

// A public meeting for guests, and a Concordia that knows one member.
class HandoffUnderTest {
public:
	HandoffUnderTest() : guest(service) {
		service.services->config.discord_handoff = {.concordia_origin = "http://127.0.0.1:1", .guild_id = kGuild};
		service.services->ask_concordia = [this](const std::string&, const portus::FetchRequest& request) {
			if (during_call) during_call();
			const Json asked = Json::parse(request.body);
			portus::FetchResponse response;
			response.status = 200;
			response.body = Json::object({{"meetingId", asked.at("meetingId")}, {"audience", asked.at("audience")},
				{"guildId", kGuild}, {"discordUserId", kMember}, {"displayName", "Member"}}).dump();
			return response;
		};
		MeetingBrowser organizer(service);
		organizer.log_in("cr-organizer");
		id = organizer.create_meeting(meeting_body_with("guestResponses", true));
	}

	portus::Reply hand_over() { return guest.send("POST", "/" + id + "/discord-handoff", kCode); }

	MeetingFixture service;
	MeetingBrowser guest;
	std::function<void()> during_call;
	std::string id;
};

}

AEDILIS_TEST(a_discord_member_answers_without_a_login) {
	HandoffUnderTest test;
	const portus::Reply reply = test.hand_over();
	CHECK(reply.status == 200);
	CHECK(reply.body == R"({"linked":true,"displayName":"Member"})");
	const std::string cookie = set_cookie(reply, kDiscordCookie);
	for (const std::string& attribute : {std::string("HttpOnly"), std::string("Secure"), std::string("SameSite=Lax"),
			 std::string("Max-Age=43200"), "Path=/api/meetings/" + test.id}) {
		CHECK(cookie.contains(attribute));
	}

	CHECK(test.guest.send("POST", "/" + test.id + "/responses", answer_body("Member")).status == 201);
	const Json seen = json_of(test.guest.get("/" + test.id));
	CHECK(seen.at("discordRespondent").at("displayName").as_string() == "Member");
	CHECK(!seen.at("canManage").as_bool());
	CHECK(seen.at("responses").items().at(0).at("canEdit").as_bool());
	CHECK(!test.service.send({.path = "/" + test.id}).body.contains(kMember));
	CHECK(test.guest.send("DELETE", "/" + test.id, Json::object({{"revision", 1}})).status == 403);
}

AEDILIS_TEST(a_member_who_returns_keeps_the_answer) {
	HandoffUnderTest test;
	static_cast<void>(test.hand_over());
	CHECK(test.guest.send("POST", "/" + test.id + "/responses", answer_body("Member")).status == 201);
	test.guest.cookies.clear();
	static_cast<void>(test.hand_over());
	CHECK(test.service.tables->rows.respondents.size() == 1);
	CHECK(json_of(test.guest.get("/" + test.id)).at("responses").items().at(0).at("canEdit").as_bool());
}

AEDILIS_TEST(a_handoff_needs_a_code_and_its_settings) {
	HandoffUnderTest test;
	const portus::Reply invalid =
		test.guest.send("POST", "/" + test.id + "/discord-handoff", Json::object({{"code", "short"}}));
	CHECK(invalid.status == 400);
	CHECK(error_of(invalid) == "Discordの回答ボタンから新しいリンクを取得してください");
	test.service.services->config.discord_handoff.reset();
	const portus::Reply off = test.hand_over();
	CHECK(off.status == 503);
	CHECK(error_of(off) == "Discord本人確認は設定待ちです");
	CHECK(test.service.tables->rows.respondents.empty());
}

AEDILIS_TEST(a_handoff_is_for_open_public_meetings_with_guests) {
	constexpr const char* kRefusal = "この予定ではDiscordからの回答を受け付けていません";
	HandoffUnderTest test;
	// Look the meeting up each time: a refused request may replace the rows.
	const auto meeting = [&test]() -> StoredMeeting& { return test.service.tables->rows.meetings.front(); };
	meeting().accepts_guests = false;
	CHECK(error_of(test.hand_over()) == kRefusal);
	meeting().accepts_guests = true;
	meeting().state = "finalized";
	CHECK(error_of(test.hand_over()) == kRefusal);
	meeting().state = "open";
	test.service.tables->booking.rows.audiences.at(test.id).visibility = aedilis::booking_access::Visibility::Private;
	CHECK(error_of(test.hand_over()) == kRefusal);
}

AEDILIS_TEST(a_meeting_that_closes_during_the_handoff_is_refused) {
	HandoffUnderTest test;
	test.during_call = [&test] {
		CHECK(!test.service.tables->is_in_transaction());
		test.service.tables->rows.meetings.front().state = "cancelled";
	};
	CHECK(test.hand_over().status == 403);
	CHECK(test.service.tables->rows.respondents.empty());
	CHECK(test.guest.cookies.empty());
}

AEDILIS_TEST(a_discord_participant_signs_off) {
	HandoffUnderTest test;
	static_cast<void>(test.hand_over());
	CHECK(test.service.tables->rows.devices.size() == 1);
	const portus::Reply reply = test.guest.send("DELETE", "/" + test.id + "/discord-session", Json::object());
	CHECK(reply.status == 200);
	CHECK(set_cookie(reply, kDiscordCookie).contains("Max-Age=0"));
	CHECK(test.service.tables->rows.devices.empty());
	CHECK(test.guest.send("DELETE", "/" + test.id + "/discord-session", Json::object()).status == 200);
}
