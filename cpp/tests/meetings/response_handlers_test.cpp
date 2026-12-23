// The routes of the answers (test/meeting-participation.test.ts).
#include <string>

#include "support/meeting_fixture.hpp"
#include "support/meeting_samples.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using portus::Json;

class AnswersUnderTest {
public:
	explicit AnswersUnderTest(bool accepts_guests) : guest(service) {
		MeetingBrowser organizer(service);
		organizer.log_in("cr-organizer");
		path = "/" + organizer.create_meeting(meeting_body_with("guestResponses", accepts_guests)) + "/responses";
	}

	MeetingFixture service;
	MeetingBrowser guest;
	std::string path;
};

}

AEDILIS_TEST(a_guest_answers_with_the_device_of_the_browser) {
	AnswersUnderTest one(true);
	const portus::Reply early = one.guest.send("POST", one.path, answer_body());
	CHECK(early.status == 401);
	CHECK(error_of(early) == "Cookieを有効にしてください");
	static_cast<void>(one.guest.send("POST", "/session", Json::object()));
	const portus::Reply answered = one.guest.send("POST", one.path, answer_body());
	CHECK(answered.status == 201);
	CHECK(answered.body == R"({"ok":true})");
	CHECK(one.service.tables->response().name == "Guest");
}

AEDILIS_TEST(a_meeting_without_guests_wants_a_login) {
	AnswersUnderTest one(false);
	static_cast<void>(one.guest.send("POST", "/session", Json::object()));
	CHECK(one.guest.send("POST", one.path, answer_body()).status == 401);
	MeetingBrowser member(one.service);
	member.log_in("cr-member");
	CHECK(member.send("POST", one.path, answer_body("Member")).status == 201);
	CHECK(one.service.tables->response().name == "Member");
}

AEDILIS_TEST(an_author_changes_and_deletes_the_answer) {
	AnswersUnderTest one(true);
	static_cast<void>(one.guest.send("POST", "/session", Json::object()));
	CHECK(one.guest.send("POST", one.path, answer_body()).status == 201);
	const std::string path = one.path + "/" + one.service.tables->response().id;
	Json change = answer_body("Renamed");
	change.set("revision", 1);
	MeetingBrowser other(one.service);
	static_cast<void>(other.send("POST", "/session", Json::object()));
	CHECK(other.send("PATCH", path, change).status == 403);
	CHECK(one.guest.send("PATCH", path, change).status == 200);
	CHECK(one.service.tables->response().name == "Renamed");
	CHECK(one.guest.send("DELETE", path, Json::object({{"revision", 1}})).status == 409);
	CHECK(one.guest.send("DELETE", path, Json::object({{"revision", 2}})).status == 200);
	CHECK(one.service.tables->rows.responses.empty());
}

// With a session Cernere only permits what the user may do, so somebody else's answer is refused before the handler.
AEDILIS_TEST(a_session_reaches_only_its_own_answers) {
	AnswersUnderTest one(true);
	static_cast<void>(one.guest.send("POST", "/session", Json::object()));
	CHECK(one.guest.send("POST", one.path, answer_body()).status == 201);
	MeetingBrowser member(one.service);
	member.log_in("cr-member");
	const std::string path = one.path + "/" + one.service.tables->response().id;
	CHECK(member.send("DELETE", path, Json::object({{"revision", 1}})).status != 200);
	CHECK(one.service.tables->rows.responses.size() == 1);
}

AEDILIS_TEST(a_refused_answer_leaves_no_identity_behind) {
	AnswersUnderTest one(false);
	MeetingBrowser member(one.service);
	member.log_in("cr-member");
	const std::size_t known = one.service.tables->rows.identities.size();
	Json outdated = answer_body("Member");
	outdated.set("meetingRevision", 2);
	CHECK(member.send("POST", one.path, outdated).status == 409);
	CHECK(one.service.tables->rows.identities.size() == known);
}
