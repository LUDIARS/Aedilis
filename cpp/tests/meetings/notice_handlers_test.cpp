// Turning notices on and off and looking at them (meetings-session.md §9.10).
#include <string>

#include "support/meeting_fixture.hpp"
#include "support/meeting_samples.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using portus::Json;

const Json kOn = Json::object({{"enabled", true}});
const Json kOff = Json::object({{"enabled", false}});

// Somebody who is signed in, has an identity, and has linked Discord in Cernere.
class NoticesUnderTest {
public:
	NoticesUnderTest() : browser(service) {
		service.services->config.sends_notices = true;
		service.services->ask_cernere = [this](std::string_view, std::string_view action, const Json& payload) {
			CHECK(!service.tables->is_in_transaction());
			CHECK(action == "get_identity_claims");
			CHECK(payload.dump() == R"({"userId":"cr-member","claims":["discord_id"]})");
			return claims;
		};
		browser.log_in("cr-member");
		static_cast<void>(browser.send("POST", "/session", Json::object()));
	}

	[[nodiscard]] bool wants_notices() const { return service.tables->rows.identities.front().wants_notices; }

	MeetingFixture service;
	MeetingBrowser browser;
	Json claims = Json::object({{"discord_id", "987654321098765432"}});
};

}

AEDILIS_TEST(notices_are_for_linked_discord_accounts) {
	NoticesUnderTest test;
	CHECK(test.browser.send("POST", "/session/notifications", kOn).status == 200);
	CHECK(test.wants_notices());
	CHECK(test.browser.send("POST", "/session/notifications", kOff).status == 200);
	CHECK(!test.wants_notices());

	test.claims = Json::object({{"discord_id", Json()}});
	const portus::Reply unlinked = test.browser.send("POST", "/session/notifications", kOn);
	CHECK(unlinked.status == 409);
	CHECK(error_of(unlinked) == "CernereでDiscordアカウントを連携してください");
	CHECK(!test.wants_notices());
}

AEDILIS_TEST(notices_can_always_be_turned_off) {
	NoticesUnderTest test;
	CHECK(test.browser.send("POST", "/session/notifications", kOn).status == 200);
	test.service.services->config.sends_notices = false;
	const portus::Reply on = test.browser.send("POST", "/session/notifications", kOn);
	CHECK(on.status == 503);
	CHECK(error_of(on) == "Discord通知は管理者による設定待ちです");
	test.service.services->ask_cernere = [](std::string_view, std::string_view, const Json&) -> Json {
		throw aedilis::cernere::ProjectRequestError("not connected");
	};
	CHECK(test.browser.send("POST", "/session/notifications", kOff).status == 200);
	CHECK(!test.wants_notices());
}

AEDILIS_TEST(notice_settings_need_a_login_and_a_boolean) {
	NoticesUnderTest test;
	const portus::Reply invalid =
		test.browser.send("POST", "/session/notifications", Json::object({{"enabled", "yes"}}));
	CHECK(invalid.status == 400);
	CHECK(error_of(invalid) == "通知設定が不正です");
	for (const MeetingCall& call : {MeetingCall{.method = "POST", .path = "/session/notifications", .body = kOn.dump()},
			 MeetingCall{.path = "/session/notifications"},
			 MeetingCall{.method = "POST", .path = "/session/notifications/retry"}}) {
		const portus::Reply reply = test.service.send(call);
		CHECK(reply.status == 401);
		CHECK(error_of(reply) == "Cernereにログインしてください");
	}
}

AEDILIS_TEST(failed_notices_are_shown_and_sent_again) {
	NoticesUnderTest test;
	CHECK(test.browser.send("POST", "/session/notifications", kOn).status == 200);
	StoredNotice notice;
	notice.id = "notice";
	notice.recipient_id = test.service.tables->rows.identities.front().id;
	notice.event = "response_added";
	notice.status = "failed";
	notice.attempts = 8;
	notice.last_error = "discord_http_403";
	test.service.tables->rows.notices.push_back(notice);
	CHECK(test.browser.get("/session/notifications").body == R"({"items":[{"id":"notice","event":"response_added",)"
		R"("status":"failed","attempts":8,"error":"discord_http_403"}]})");
	CHECK(test.browser.send("POST", "/session/notifications/retry", Json::object()).status == 200);
	const StoredNotice& again = test.service.tables->rows.notices.front();
	CHECK(again.status == "pending");
	CHECK(again.attempts == 0);
	CHECK(again.due_at > 0);
	CHECK(!again.last_error);
}
