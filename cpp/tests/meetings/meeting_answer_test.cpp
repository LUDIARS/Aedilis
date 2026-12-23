// The checks in front of every meeting route and the replies to failures (test/meeting-scoped-routes.test.ts,
// test/meeting-scoped-identity.test.ts; meetings-core.md §2.1).
#include <stdexcept>
#include <string>

#include "meetings/meeting_cookies.hpp"
#include "meetings/request_rate.hpp"
#include "support/meeting_fixture.hpp"
#include "support/meeting_samples.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using aedilis::meetings::kDeviceCookie;
using aedilis::meetings::kSessionCookie;
using portus::Json;

}

AEDILIS_TEST(changes_come_from_our_pages_as_json) {
	MeetingFixture service;
	const auto post = [&service](portus::HeaderList headers) {
		return service.send({.method = "POST", .path = "/session", .headers = std::move(headers)});
	};
	CHECK(post({{"origin", "https://evil.example"}}).status == 403);
	CHECK(post({{"origin", ""}}).status == 403);
	CHECK(post({{"sec-fetch-site", "cross-site"}}).status == 403);
	const portus::Reply form = post({{"content-type", "text/plain"}});
	CHECK(form.status == 400);
	CHECK(error_of(form) == "JSON形式で送信してください");
	CHECK(service.tables->rows.identities.empty());
	CHECK(post({{"content-type", "Application/JSON; charset=utf-8"}, {"sec-fetch-site", "same-origin"}}).status == 200);
}

AEDILIS_TEST(no_answer_is_cached) {
	MeetingFixture service;
	CHECK(header_values(service.send({.path = "/config"}), "Cache-Control") == std::vector<std::string>{"no-store"});
	CHECK(header_values(service.send({.path = "/unknown"}), "Cache-Control") == std::vector<std::string>{"no-store"});
}

AEDILIS_TEST(changes_are_counted_by_address) {
	MeetingFixture service;
	for (int i = 0; i < aedilis::meetings::kMaxChangesPerWindow; ++i) {
		CHECK(service.send({.method = "POST", .path = "/session/login/start"}).status == 200);
	}
	const portus::Reply reply = service.send({.method = "POST", .path = "/session/login/start"});
	CHECK(reply.status == 429);
	CHECK(service.send({.path = "/config"}).status == 200);
}

// A Cernere token must not silently count as a guest's request.
AEDILIS_TEST(old_credentials_are_refused) {
	MeetingFixture service;
	for (const portus::HeaderList& headers : {portus::HeaderList{{"cookie", "a=b; cernere_token=v4.public.legacy"}},
			 portus::HeaderList{{"authorization", "Bearer v4.public.legacy"}}}) {
		for (const MeetingCall& call : {MeetingCall{.method = "POST", .path = "/session", .headers = headers},
				 MeetingCall{.path = "/mine", .headers = headers}, MeetingCall{.method = "POST", .headers = headers}}) {
			const portus::Reply reply = service.send(call);
			CHECK(reply.status == 401);
			CHECK(error_of(reply) == "会議専用のログインをやり直してください");
			CHECK(header_values(reply, "Set-Cookie").empty());
		}
	}
	CHECK(service.send({.path = "/mine", .headers = {{"cookie", "x_cernere_token=1"}}}).status == 200);
}

AEDILIS_TEST(a_guest_gets_a_device_without_asking_cernere) {
	MeetingFixture service;
	const portus::Reply reply = service.send({.method = "POST", .path = "/session"});
	CHECK(reply.status == 200);
	CHECK(reply.body == R"({"linked":false,"notifications":false})");
	CHECK(set_cookie(reply, kDeviceCookie).contains("Path=/api/meetings;"));
	CHECK(service.authority.calls().empty());
}

// Asking Cernere takes time; no transaction may be open meanwhile.
AEDILIS_TEST(cernere_is_never_asked_in_a_transaction) {
	MeetingFixture service;
	MeetingBrowser browser(service);
	browser.log_in("cr-organizer");
	const std::string id = browser.create_meeting(meeting_body());
	// Outside the loop: the last override stays registered and also answers the request after the loop.
	bool was_asked = false;
	for (const char* const action : {"check", "authorize", "consume"}) {
		was_asked = false;
		service.authority.override_answer(action, [&](Json&) {
			was_asked = true;
			CHECK(!service.tables->is_in_transaction());
		});
		CHECK(browser.get("/mine").status == 200);
		CHECK(was_asked);
	}
	CHECK(browser.get("/" + id).status == 200);
}

// What was allowed when Cernere gave its permit may have changed when the transaction begins.
AEDILIS_TEST(permissions_are_checked_again_after_the_permit) {
	MeetingFixture service;
	MeetingBrowser browser(service);
	browser.log_in("cr-organizer");
	const std::string id = browser.create_meeting(meeting_body());
	service.authority.override_answer("consume", [&](Json&) {
		service.tables->rows.identities.front().user_id = "somebody-else";
	});
	Json change = meeting_body_with("title", "Taken over");
	change.set("revision", 1);
	CHECK(browser.send("PATCH", "/" + id, change).status != 200);
	CHECK(service.tables->meeting().title == "Review");
}

AEDILIS_TEST(a_session_that_cannot_be_checked_ends) {
	MeetingFixture service;
	MeetingBrowser browser(service);
	browser.log_in("cr-organizer");
	service.authority.override_answer("check", [](Json&) { throw std::runtime_error("private detail"); });
	const portus::Reply reply = browser.get("/mine");
	CHECK(reply.status == 503);
	CHECK(error_of(reply) == "処理結果を確認できませんでした。再送前に現在の状態を確認してください");
	CHECK(set_cookie(reply, kSessionCookie).contains("Max-Age=0"));
	CHECK(service.log->records().size() == 1);
	CHECK(service.log->records().front().msg == "[meetings] request failed Error");
}

AEDILIS_TEST(a_session_asks_only_for_listed_operations) {
	MeetingFixture service;
	MeetingBrowser browser(service);
	browser.log_in("cr-organizer");
	const portus::Reply head = browser.send({.method = "HEAD", .path = "/mine"});
	CHECK(head.status == 403);
	const portus::Reply mixed = browser.send(
		{.path = "/mine", .headers = {{"x-glab-booking-context", "anything"}}});
	CHECK(mixed.status == 403);
	CHECK(error_of(mixed) == "認証経路を混在させないでください");
}

AEDILIS_TEST(failures_do_not_say_why) {
	MeetingFixture service;
	const portus::Reply broken = service.send({.method = "POST", .path = "/unknown/discord-handoff", .body = "{"});
	CHECK(broken.status == 404);	// the meeting comes first
	service.tables->failing_text = "meeting_poll";
	const portus::Reply failed = service.send({.path = "/some-meeting"});
	CHECK(failed.status == 503);
	CHECK(service.log->records().back().msg == "[meetings] request failed DatabaseError");
}

AEDILIS_TEST(an_unreadable_body_is_400) {
	MeetingFixture service;
	const portus::Reply reply = service.send({.method = "POST", .path = "", .body = "{"});
	CHECK(reply.status == 400);
	CHECK(error_of(reply) == "入力形式が不正です");
	CHECK(service.tables->rows.identities.empty());
	CHECK(service.tables->rows.meetings.empty());
}
