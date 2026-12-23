// The meeting API as GLab uses it (test/glab-handoff.test.ts, test/glab-meeting-target.test.ts).
#include <string>

#include "support/meeting_fixture.hpp"
#include "support/meeting_samples.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using portus::Json;

class GlabUnderTest {
public:
	GlabUnderTest() {
		const portus::Reply created = service.send_from_glab("member", {.method = "POST", .body = meeting_body().dump()});
		CHECK(created.status == 201);
		path = "/" + json_of(created).at("id").as_string();
	}

	portus::Reply send(const std::string& user_id, const std::string& method, const std::string& below,
		const Json& body = Json::object()) {
		return service.send_from_glab(user_id, {.method = method, .path = path + below, .body = body.dump()});
	}

	MeetingFixture service;
	std::string path;
};

const Json kChoice = Json::object({{"slotId", "slot-a"}, {"revision", 1}});

}

AEDILIS_TEST(glab_acts_for_its_user) {
	GlabUnderTest glab;
	CHECK(glab.service.tables->rows.identities.front().user_id == "member");
	CHECK(json_of(glab.send("member", "GET", "")).at("canManage").as_bool());
	CHECK(!json_of(glab.send("other", "GET", "")).at("canManage").as_bool());
	Json change = meeting_body_with("title", "Other");
	change.set("revision", 1);
	CHECK(glab.send("other", "PATCH", "", change).status == 403);
	CHECK(glab.send("member", "PATCH", "", change).status == 200);
}

AEDILIS_TEST(glab_may_limit_a_meeting_to_a_group_of_its_user) {
	MeetingFixture service;
	Json body = meeting_body_with("visibility", "internal");
	body.set("group", Json::object({{"kind", "team"}, {"id", "project-a"}}));
	const portus::Reply created = service.send_from_glab("member", {.method = "POST", .body = body.dump()});
	CHECK(created.status == 201);
	const std::string path = "/" + json_of(created).at("id").as_string();
	CHECK(json_of(service.send_from_glab("member", {.path = path})).at("group").at("name").as_string() == "制作A");
	CHECK(service.send({.path = path}).status == 404);
}

AEDILIS_TEST(only_glab_takes_a_meeting_over) {
	GlabUnderTest glab;
	for (const char* const action : {"/glab-event/finalize", "/glab-event/cancel"}) {
		const portus::Reply reply =
			glab.service.send({.method = "POST", .path = glab.path + action, .body = kChoice.dump()});
		CHECK(reply.status == 403);
		CHECK(error_of(reply) == "GLABから操作してください");
	}
	const portus::Reply first = glab.send("member", "POST", "/glab-event/finalize", kChoice);
	CHECK(first.status == 200);
	CHECK(json_of(first).at("createdBy").as_string() == "member");
	CHECK(glab.send("member", "POST", "/glab-event/finalize", kChoice).body == first.body);
	CHECK(glab.send("other", "POST", "/glab-event/finalize", kChoice).status == 403);
	const portus::Reply cancelled = glab.send("member", "POST", "/glab-event/cancel");
	CHECK(cancelled.status == 200);
	CHECK(cancelled.body == R"({"ok":true})");
	CHECK(glab.service.tables->meeting().state == "cancelled");
}

AEDILIS_TEST(an_assertion_is_for_one_request) {
	GlabUnderTest glab;
	MeetingCall call{.method = "POST", .path = "", .body = meeting_body().dump()};
	call.headers = {{"authorization", glab.service.login.authorization("member")},
		{"x-glab-booking-context", "not.signed"}};
	const portus::Reply reply = glab.service.send(call);
	CHECK(reply.status == 503);
	CHECK(glab.service.log->records().back().msg == "[meetings] request failed InvalidBookingContext");
	CHECK(glab.service.tables->rows.meetings.size() == 1);
}

// GLab may not take part in a login.
AEDILIS_TEST(glab_does_not_reach_the_session_routes) {
	MeetingFixture service;
	for (const char* const path : {"/session", "/session/login/start", "/session/logout"}) {
		const portus::Reply reply = service.send_from_glab("member",
			{.method = "POST", .path = path, .headers = {{"origin", "https://glab.example"}}});
		CHECK(reply.status == 403);
		CHECK(error_of(reply) == "同じサイトから操作してください");
	}
}
