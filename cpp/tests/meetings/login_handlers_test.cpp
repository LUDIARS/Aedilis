// Signing in and out on the meeting pages (test/meeting-scoped-routes.test.ts).
#include <stdexcept>
#include <string>

#include "meetings/meeting_cookies.hpp"
#include "support/meeting_fixture.hpp"
#include "support/meeting_samples.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using aedilis::meetings::kLoginNonceCookie;
using aedilis::meetings::kSessionCookie;
using portus::Json;

Json completion(std::string_view nonce) {
	return Json::object({{"nonce", nonce}, {"code", "cr-organizer"}, {"verifier", std::string(43, 'v')}});
}

}

AEDILIS_TEST(a_login_starts_on_our_own_pages_only) {
	MeetingFixture service;
	const portus::Reply foreign = service.send(
		{.method = "POST", .path = "/session/login/start", .headers = {{"origin", "https://evil.example"}}});
	CHECK(foreign.status == 403);
	CHECK(error_of(foreign) == "同じサイトから操作してください");
	const portus::Reply started = service.send({.method = "POST", .path = "/session/login/start"});
	CHECK(started.status == 200);
	CHECK(set_cookie(started, kLoginNonceCookie).starts_with(
		std::string(kLoginNonceCookie) + "=" + json_of(started).at("nonce").as_string()));
}

AEDILIS_TEST(a_login_gives_a_protected_cookie_and_nothing_else) {
	MeetingFixture service;
	MeetingBrowser browser(service);
	const std::string nonce =
		json_of(browser.send("POST", "/session/login/start", Json::object())).at("nonce").as_string();
	const portus::Reply wrong = browser.send("POST", "/session/login/complete", completion("wrong"));
	CHECK(wrong.status == 403);
	CHECK(error_of(wrong) == "ログインをやり直してください");
	CHECK(service.exchanged_codes.empty());

	const portus::Reply completed = browser.send("POST", "/session/login/complete", completion(nonce));
	CHECK(completed.status == 200);
	CHECK(completed.body == R"({"ok":true})");
	const std::string cookie = set_cookie(completed, kSessionCookie);
	for (const char* const attribute : {"Secure", "HttpOnly", "SameSite=Strict", "Path=/"}) {
		CHECK(cookie.contains(attribute));
	}
	CHECK(!cookie.contains("Domain="));
	for (const std::string& header : header_values(completed, "Set-Cookie")) CHECK(!header.contains("token-"));
	CHECK(set_cookie(completed, kLoginNonceCookie).contains("Max-Age=0"));

	const portus::Reply identity = browser.send("POST", "/session", Json::object());
	CHECK(json_of(identity).at("linked").as_bool());
	bool is_permitted = false;
	for (const FakeAuthority::Call& call : service.authority.calls()) {
		is_permitted |= call.action == "authorize" && call.body.at("action").as_string() == "meetings.session.ensure";
	}
	CHECK(is_permitted);
}

AEDILIS_TEST(a_logout_counts_even_when_cernere_does_not_answer) {
	MeetingFixture service;
	MeetingBrowser browser(service);
	browser.log_in("cr-organizer");
	const auto cookies = browser.cookies;
	service.authority.override_answer("revoke", [](Json&) { throw std::runtime_error("unavailable"); });
	const portus::Reply reply = browser.send("POST", "/session/logout", Json::object());
	CHECK(reply.status == 503);
	CHECK(set_cookie(reply, kSessionCookie).contains("Max-Age=0"));
	browser.cookies = cookies;
	CHECK(browser.send("POST", "/session", Json::object()).status == 401);
}

AEDILIS_TEST(there_are_no_logins_without_https) {
	MeetingFixture service;
	service.services->config.is_https = false;
	for (const char* const path : {"/session/login/start", "/session/login/complete", "/session/logout"}) {
		const portus::Reply reply = service.send({.method = "POST", .path = path});
		CHECK(reply.status == 503);
		CHECK(error_of(reply) == "HTTPSとCernereログイン設定を確認してください");
	}
}
