// Who a browser is, and giving it to an account (identity.ts; meetings-session.md §7.6–§7.8, §9.10).
#include <string>

#include "meetings/device_credential.hpp"
#include "meetings/meeting_cookies.hpp"
#include "portus/util.hpp"
#include "support/meeting_fixture.hpp"
#include "support/meeting_samples.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using aedilis::meetings::kDeviceCookie;
using aedilis::meetings::kDeviceSeconds;
using portus::Json;

}

AEDILIS_TEST(a_browser_keeps_its_identity) {
	MeetingFixture service;
	MeetingBrowser browser(service);
	const portus::Reply first = browser.send("POST", "/session", Json::object());
	const std::string cookie = set_cookie(first, kDeviceCookie);
	for (const char* const attribute : {"Max-Age=15552000", "HttpOnly", "Secure", "SameSite=Lax"}) {
		CHECK(cookie.contains(attribute));
	}
	CHECK(service.tables->rows.devices.size() == 1);
	CHECK(!cookie.contains(service.tables->rows.devices.front().digest));
	const portus::Reply second = browser.send("POST", "/session", Json::object());
	CHECK(header_values(second, "Set-Cookie").empty());
	CHECK(service.tables->rows.identities.size() == 1);
}

AEDILIS_TEST(without_https_the_device_cookie_is_not_secure) {
	MeetingFixture service;
	service.services->config.is_https = false;
	const portus::Reply reply = service.send({.method = "POST", .path = "/session"});
	CHECK(reply.status == 200);
	CHECK(!set_cookie(reply, kDeviceCookie).contains("Secure"));
}

AEDILIS_TEST(a_login_gets_an_identity_without_a_device) {
	MeetingFixture service;
	MeetingBrowser browser(service);
	browser.log_in("cr-member");
	const portus::Reply reply = browser.send("POST", "/session", Json::object());
	CHECK(reply.body == R"({"linked":true,"notifications":false})");
	CHECK(set_cookie(reply, kDeviceCookie).empty());
	CHECK(service.tables->rows.identities.size() == 1);
	CHECK(service.tables->rows.identities.front().user_id == "cr-member");
	CHECK(service.tables->rows.devices.empty());
}

AEDILIS_TEST(a_browser_is_given_to_the_account) {
	MeetingFixture service;
	MeetingBrowser browser(service);
	static_cast<void>(browser.send("POST", "/session", Json::object()));
	CHECK(browser.cookies.contains(kDeviceCookie));
	browser.log_in("cr-member");
	const portus::Reply reply = browser.send("POST", "/session/link", Json::object());
	CHECK(reply.status == 200);
	CHECK(service.tables->rows.identities.front().user_id == "cr-member");
	CHECK(service.tables->rows.devices.empty());
	CHECK(!browser.cookies.contains(kDeviceCookie));
}

AEDILIS_TEST(a_browser_needs_a_login_to_be_given_away) {
	MeetingFixture service;
	MeetingBrowser browser(service);
	static_cast<void>(browser.send("POST", "/session", Json::object()));
	const portus::Reply reply = browser.send("POST", "/session/link", Json::object());
	CHECK(reply.status == 401);
	CHECK(error_of(reply) == "Cernereへのログインが必要です");
	CHECK(!service.tables->rows.identities.front().user_id);
}

AEDILIS_TEST(a_browser_of_another_account_is_not_given_away) {
	MeetingFixture service;
	MeetingBrowser browser(service);
	static_cast<void>(browser.send("POST", "/session", Json::object()));
	service.tables->rows.identities.front().user_id = "somebody-else";
	browser.log_in("cr-member");
	const portus::Reply reply = browser.send("POST", "/session/link", Json::object());
	CHECK(reply.status == 409);
	CHECK(error_of(reply) == "別のアカウントに登録済みです");
	CHECK(service.tables->rows.identities.front().user_id == "somebody-else");
}
