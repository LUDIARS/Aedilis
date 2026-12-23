// The checks before every handler (meet.md §2.0, §9.3).
#include "meet/meet_answer.hpp"

#include <string>
#include <utility>
#include <vector>

#include "support/meet_fixture.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using portus::Json;

const Json kNoGroups = Json::array();

}

AEDILIS_TEST(managed_meet_needs_a_login_to_aedilis) {
	MeetFixture service;
	CHECK(service.get("", "/status").status == 401);
	CHECK(error_of(service.get("", "/status")) == "unauthorized");
	CHECK(error_of(service.send("", {.path = "/status", .headers = {{"authorization", "Bearer x"}}})) == "invalid_token");
	const portus::Reply other_project = service.send("",
		{.path = "/status", .headers = {{"authorization", service.login.authorization("owner", {}, "another")}}});
	CHECK(other_project.status == 403);
	CHECK(error_of(other_project) == "Aeへログインしてください");
	CHECK(service.get("owner", "/status").status == 200);
}

AEDILIS_TEST(meet_changes_come_from_our_pages_as_json) {
	MeetFixture service;
	const auto refused = [&service](ApiCall call) {
		const portus::Reply reply = service.send("owner", std::move(call));
		return reply.status == 403 && error_of(reply) == "同じサイトから操作してください";
	};
	CHECK(refused({.method = "POST", .path = "/poll", .headers = {{"origin", "https://evil.example"}}}));
	CHECK(refused({.method = "POST", .path = "/poll", .headers = {{"content-type", "text/plain"}}}));
	CHECK(refused({.method = "POST", .path = "/poll", .headers = {{"content-type", "Application/JSON"}}}));
	CHECK(refused({.method = "HEAD", .path = "/status"}));
	// The check comes before the login.
	CHECK(service.send("", {.method = "POST", .path = "/poll", .headers = {{"origin", "null"}}}).status == 403);
}

AEDILIS_TEST(no_answer_of_managed_meet_is_kept) {
	MeetFixture service;
	const std::vector<std::string> no_store = {"no-store"};
	const std::vector<std::string> no_referrer = {"no-referrer"};
	for (const std::string& user : {std::string(), std::string("owner")}) {
		const portus::Reply reply = service.get(user, "/status");
		CHECK(header_values(reply, "Cache-Control") == no_store);
		CHECK(header_values(reply, "Referrer-Policy") == no_referrer);
	}
}

AEDILIS_TEST(a_signed_meet_request_counts_only_as_it_was_signed) {
	MeetFixture service;
	CHECK(service.send_from_glab("owner", kNoGroups, {.path = "/status"}).status == 200);
	// GLab's requests do not come from our pages.
	const ApiCall call{.method = "POST", .path = "/missing", .headers = {{"origin", "https://glab.example"}}};
	CHECK(service.send_from_glab("owner", kNoGroups, call).status == 404);

	const std::string token = service.login.authorization("owner", {}, "aedilis");
	ApiCall moved_call = signed_by_glab({.path = "/status"}, "/api/meet", "owner", kNoGroups, token);
	moved_call.path = "/another";
	const portus::Reply moved = service.send("", moved_call);
	CHECK(moved.status == 403);
	CHECK(error_of(moved) == "GLabからの依頼を確認できません");
	const ApiCall stolen = signed_by_glab({.path = "/status"}, "/api/meet", "owner", kNoGroups,
		service.login.authorization("attacker", {}, "aedilis"));
	CHECK(service.send("", stolen).status == 403);
}

AEDILIS_TEST(unexpected_meet_failures_say_nothing) {
	MeetFixture service;
	const portus::Reply no_json = service.send("owner", {.method = "POST", .path = "/oauth/start", .body = "{"});
	CHECK(no_json.status == 503);
	CHECK(error_of(no_json) == aedilis::meet::kMeetFailure);
	CHECK(service.send("", {.path = "/status", .headers = {{"cookie", "cernere_token=%"}}}).status == 503);
	CHECK(service.log->records().empty());	// these are mistakes of the caller

	service.tables->failing_text = "meet_organizer";
	const portus::Reply no_database = service.get("owner", "/status");
	CHECK(no_database.status == 503);
	CHECK(error_of(no_database) == aedilis::meet::kMeetFailure);
	CHECK(service.log->records().size() == 1);
	CHECK(service.log->records().front().msg == "[meet] request failed DatabaseError");
}
