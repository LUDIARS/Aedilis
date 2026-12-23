// Connecting Google accounts (meet.md §9.2, §9.4).
#include "meet/oauth_handlers.hpp"

#include <string>
#include <string_view>
#include <vector>

#include "portus/crypto.hpp"
#include "portus/util.hpp"
#include "support/meet_fixture.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using portus::Json;

const Json kNoGroups = Json::array();
const Json kOwnerGroups = Json::array({organization("org-1", "GLab", true), organization("org-2", "Other")});

constexpr const char* kCookie = "aedilis_meet_oauth";
constexpr const char* kExpired = "Google認可が失効しました";
constexpr const char* kStartAgain = "Google認可をやり直してください";

Json start_body(const char* mode) {
	return Json::object({{"mode", mode}});
}

Json glab_start_body(const char* mode, const char* organization_id = nullptr) {
	Json body = Json::object({{"mode", mode}, {"redirectUri", kGlabRedirectUri}});
	if (organization_id) body.set("organizationId", organization_id);
	return body;
}

// The state in the address that the reply sends the browser to.
std::string state_of(const portus::Reply& started) {
	return query_value(json_of(started).at("url").as_string(), "state");
}

// Google sends the browser of the user to our callback.
portus::Reply come_back(MeetFixture& service, const std::string& user_id, const std::string& state,
	const std::string& cookie, const std::string& more = "&code=the-code") {
	return service.send(user_id, {.path = "/oauth/callback?state=" + state + more,
		.headers = {{"cookie", std::string(kCookie) + "=" + cookie}}});
}

portus::Reply complete_at_glab(MeetFixture& service, const std::string& user_id, const Json& groups,
	const std::string& state) {
	return service.post_from_glab(user_id, groups, "/oauth/complete",
		Json::object({{"state", state}, {"code", "the-code"}}));
}

bool is_refused(const portus::Reply& reply, int status, std::string_view sentence) {
	return reply.status == status && error_of(reply) == sentence;
}

}

AEDILIS_TEST(an_administrator_connects_the_host_on_our_page) {
	MeetFixture service;
	Json body = start_body("organizer");
	body.set("returnPath", "//evil.example");
	const portus::Reply started = service.post("admin", "/oauth/start", body);
	CHECK(started.status == 200);
	const std::string url = json_of(started).at("url").as_string();
	const std::string state = state_of(started);
	CHECK(query_value(url, "code_challenge_method") == "S256");
	CHECK(query_value(url, "redirect_uri") == "https://ae.example/api/meet/oauth/callback");
	CHECK(query_value(url, "access_type") == "offline");
	CHECK(set_cookie(started, kCookie) == std::string(kCookie) + "=" + state
		+ "; Max-Age=600; Path=/api/meet/oauth; HttpOnly; Secure; SameSite=Lax");
	CHECK(service.tables->meet.attempts.size() == 1);
	CHECK(service.tables->meet.attempts.front().state_digest == portus::hex(portus::sha256(state)));

	CHECK(is_refused(service.get("admin", "/oauth/callback?code=x&state=" + state), 403, kStartAgain));
	CHECK(is_refused(come_back(service, "admin", state, std::string(43, 'x')), 403, kStartAgain));
	const portus::Reply returned = come_back(service, "admin", state, state);
	const std::vector<std::string> meetings_page = {"/meetings"};
	CHECK(returned.status == 302);
	CHECK(header_values(returned, "Location") == meetings_page);
	CHECK(returned.body.empty());
	CHECK(set_cookie(returned, kCookie)
		== std::string(kCookie) + "=; Max-Age=0; Path=/api/meet/oauth; HttpOnly; Secure; SameSite=Lax");
	CHECK(service.tables->meet.main_organizer == "admin");
	const Json& stored = service.vault.tokens.at("admin");
	CHECK(stored.at("refreshToken").as_string() == "private-refresh");
	CHECK(stored.at("metadata").dump() == R"({"subject":"google-sub","email":"owner@example.com",)"
		R"("emailVerified":true,"meetOrganizer":true})");

	CHECK(is_refused(come_back(service, "admin", state, state), 403, kExpired));
	CHECK(service.tables->meet.attempts.empty());
	CHECK(service.google.calls.size() == 2);
}

AEDILIS_TEST(people_return_to_the_meeting_they_came_from) {
	MeetFixture service;
	const std::vector<std::string> page = {"/meeting/0f8fad5b-d9cb-469f-a165-70867728950e"};
	Json body = start_body("creator");
	body.set("returnPath", page.front());
	const std::string state = state_of(service.post("owner", "/oauth/start", body));
	CHECK(header_values(come_back(service, "owner", state, state), "Location") == page);
	CHECK(!service.vault.tokens.at("owner").at("metadata").at("meetOrganizer").as_bool());
	CHECK(!service.tables->meet.main_organizer);
}

AEDILIS_TEST(only_an_administrator_chooses_the_host) {
	MeetFixture service;
	CHECK(is_refused(service.post("owner", "/oauth/start", start_body("organizer")), 403, "管理者のみ設定できます"));
	CHECK(service.google.calls.empty());
	CHECK(service.vault.requests == 0);
	CHECK(service.tables->meet.attempts.empty());
}

AEDILIS_TEST(somebody_else_cannot_finish_an_attempt) {
	MeetFixture service;
	const std::string state = state_of(service.post("owner", "/oauth/start", start_body("creator")));
	CHECK(is_refused(come_back(service, "attacker", state, state), 403, kExpired));
	CHECK(service.google.calls.empty());
	CHECK(come_back(service, "owner", state, state).status == 302);	// it was not used up
}

AEDILIS_TEST(a_new_attempt_ends_the_one_before) {
	MeetFixture service;
	const std::string first = state_of(service.post("owner", "/oauth/start", start_body("creator")));
	const std::string second = state_of(service.post("owner", "/oauth/start", start_body("creator")));
	CHECK(is_refused(come_back(service, "owner", first, first), 403, kExpired));
	service.tables->meet.attempts.front().expires_at = 1;
	CHECK(is_refused(come_back(service, "owner", second, second), 403, kExpired));
}

AEDILIS_TEST(a_cancelled_authorization_uses_up_the_attempt) {
	MeetFixture service;
	for (const std::string& answer : {std::string("&error=access_denied"), std::string("&code="), std::string(),
		"&code=" + std::string(4097, 'c')}) {
		const std::string state = state_of(service.post("owner", "/oauth/start", start_body("creator")));
		const portus::Reply returned = come_back(service, "owner", state, state, answer);
		CHECK(is_refused(returned, 400, "Google認可がキャンセルされました"));
		CHECK(!set_cookie(returned, kCookie).empty());
		CHECK(service.tables->meet.attempts.empty());
	}
	CHECK(service.google.calls.empty());
}

AEDILIS_TEST(a_host_must_be_able_to_host) {
	MeetFixture service;
	const auto finish = [&service] {
		const std::string state = state_of(service.post("admin", "/oauth/start", start_body("organizer")));
		return come_back(service, "admin", state, state);
	};
	const Json account = service.google.account;
	service.google.account.set("hd", Json());
	CHECK(is_refused(finish(), 403, "Workspace管理アカウントでMeetの作成・設定権限を許可してください"));
	service.google.account = account;
	service.google.token_answer.set("refresh_token", Json());
	CHECK(is_refused(finish(), 409, "管理アカウントでオフラインアクセスを再認可してください"));
	CHECK(service.vault.stored == 0);
	CHECK(!service.tables->meet.main_organizer);

	Json stored = google_token("owner@example.com");
	Json metadata = stored.at("metadata");
	metadata.set("subject", "google-sub");
	stored.set("metadata", metadata);
	service.vault.tokens["admin"] = stored;
	CHECK(finish().status == 302);	// the stored refresh token belongs to the same account
	CHECK(service.vault.tokens.at("admin").at("refreshToken").as_string() == "secret-refresh");
}

AEDILIS_TEST(the_account_of_a_space_is_not_replaced) {
	MeetFixture service;
	const auto finish = [&service] {
		const std::string state = state_of(service.post("owner", "/oauth/start", start_body("creator")));
		return come_back(service, "owner", state, state);
	};
	service.tables->meet.spaces[{aedilis::meet::SpaceKind::GlabEvent, "1"}] = {"host", "owner", {}, {}, "creating"};
	CHECK(finish().status == 302);
	service.tables->meet.spaces[{aedilis::meet::SpaceKind::Meeting, "poll"}] = {"host", "owner", {}, {}, "creating"};
	CHECK(finish().status == 302);	// the same account
	service.google.account.set("sub", "another-sub");
	CHECK(is_refused(finish(), 409, "作成済みMeetに紐づくGoogleアカウントは変更できません"));
}

AEDILIS_TEST(glab_gets_the_code_at_its_own_address) {
	MeetFixture service;
	const portus::Reply started =
		service.post_from_glab("admin", kNoGroups, "/oauth/start", glab_start_body("organizer"));
	CHECK(started.status == 200);
	CHECK(header_values(started, "Set-Cookie").empty());
	CHECK(query_value(json_of(started).at("url").as_string(), "redirect_uri") == kGlabRedirectUri);
	CHECK(json_of(complete_at_glab(service, "admin", kNoGroups, state_of(started))).dump() == R"({"mode":"organizer"})");
	CHECK(service.google.calls.front().request.body.ends_with(
		"&redirect_uri=https%3A%2F%2Fglab.example%2Fapi%2Fx%2Ffacility%2Fmeet%2Foauth%2Fcallback"));

	constexpr const char* kNotAllowed = "この戻り先からのGoogle認可は許可されていません";
	Json elsewhere = glab_start_body("creator");
	elsewhere.set("redirectUri", "https://evil.example/cb");
	CHECK(is_refused(service.post_from_glab("owner", kNoGroups, "/oauth/start", elsewhere), 403, kNotAllowed));
	CHECK(is_refused(service.post_from_glab("owner", kNoGroups, "/oauth/start", start_body("creator")), 403, kNotAllowed));
	CHECK(is_refused(service.post("owner", "/oauth/start", glab_start_body("creator")), 403, kNotAllowed));
}

AEDILIS_TEST(our_page_and_glab_do_not_finish_each_others_attempts) {
	MeetFixture service;
	std::string state =
		state_of(service.post_from_glab("owner", kNoGroups, "/oauth/start", glab_start_body("creator")));
	CHECK(is_refused(come_back(service, "owner", state, state), 403, kExpired));
	CHECK(is_refused(complete_at_glab(service, "owner", kNoGroups, state), 403, kExpired));

	state = state_of(service.post_from_glab("owner", kNoGroups, "/oauth/start", glab_start_body("creator")));
	CHECK(is_refused(complete_at_glab(service, "attacker", kNoGroups, state), 403, kExpired));
	CHECK(is_refused(service.post("owner", "/oauth/complete", Json::object({{"state", state}, {"code", "c"}})), 403,
		"GLabからの依頼を確認できません"));
	CHECK(is_refused(complete_at_glab(service, "owner", kNoGroups, "short"), 403, kStartAgain));

	const std::string ours = state_of(service.post("owner", "/oauth/start", start_body("creator")));
	CHECK(is_refused(complete_at_glab(service, "owner", kNoGroups, ours), 403, kExpired));
	CHECK(service.google.calls.empty());
}

AEDILIS_TEST(an_organization_is_set_up_by_its_representative) {
	MeetFixture service;
	const auto start = [&service](const Json& groups, const char* organization_id) {
		return service.post_from_glab("owner", groups, "/oauth/start", glab_start_body("organizer", organization_id));
	};
	constexpr const char* kNotRepresentative = "組織の代表者のみ設定できます";
	CHECK(is_refused(start(kOwnerGroups, "org-2"), 403, kNotRepresentative));
	CHECK(is_refused(start(kNoGroups, "org-1"), 403, kNotRepresentative));
	CHECK(is_refused(service.post_from_glab("owner", kOwnerGroups, "/oauth/start", glab_start_body("organizer")), 403,
		"管理者のみ設定できます"));

	std::string state = state_of(start(kOwnerGroups, "org-1"));
	CHECK(is_refused(complete_at_glab(service, "owner", kNoGroups, state), 403, kExpired));	// not any more
	CHECK(service.google.calls.empty());
	state = state_of(start(kOwnerGroups, "org-1"));
	CHECK(json_of(complete_at_glab(service, "owner", kOwnerGroups, state)).dump()
		== R"({"mode":"organizer","organizationId":"org-1"})");
	CHECK(service.tables->meet.organizers.at("org-1") == "owner");
	CHECK(!service.tables->meet.main_organizer);
	CHECK(is_refused(service.post_from_glab("owner", kOwnerGroups, "/oauth/start", glab_start_body("creator")), 409,
		"代表アカウントは代表用のGoogle再認可を利用してください"));
}

AEDILIS_TEST(the_status_shows_only_what_concerns_the_caller) {
	MeetFixture service;
	CHECK(service.get("owner", "/status").body == R"({"configured":true,"isAdmin":false,"organizerConnected":false,)"
		R"("isOrganizer":false,"organizations":[],"googleConnected":false,"email":null})");
	service.tables->meet.main_organizer = "admin";
	service.tables->meet.organizers["org-1"] = "owner";
	service.vault.tokens["owner"] = google_token("owner@example.com");
	CHECK(service.send_from_glab("owner", kOwnerGroups, {.path = "/status"}).body
		== R"({"configured":true,"isAdmin":false,"organizerConnected":true,"isOrganizer":false,"organizations":)"
		R"([{"id":"org-1","name":"GLab","organizerConnected":true,"isOrganizer":true}],)"
		R"("googleConnected":true,"email":"owner@example.com"})");
	const Json admin = json_of(service.get("admin", "/status"));
	CHECK(admin.at("isAdmin").as_bool());
	CHECK(admin.at("isOrganizer").as_bool());
	service.vault.is_down = true;
	CHECK(is_refused(service.get("owner", "/status"), 503, "CrのGoogle連携情報を取得できません"));
}
