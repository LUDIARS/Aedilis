// Managed Meet through GLab (test/glab-managed-meet-target.test.ts; glab.md §9.3).
#include "glab/managed_meet_target.hpp"

#include <string>
#include <string_view>

#include "support/glab_fixture.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using aedilis::booking_access::Visibility;
using portus::Json;

const std::string kOwn = "00000000-0000-4000-8000-000000000001";
const std::string kHidden = "00000000-0000-4000-8000-000000000002";
const std::string kOpen = "00000000-0000-4000-8000-000000000003";

bool is_refused(const portus::Reply& reply, int status, std::string_view error) {
	return reply.status == status && error_of(reply) == error;
}

void add_meeting(GlabFixture& glab, const std::string& id, const std::string& user_id, Visibility visibility) {
	glab.meet.add_meeting(id, user_id);
	glab.tables->booking.rows.audiences[id] = {visibility, std::nullopt};
}

portus::Reply get_space(GlabFixture& glab, const std::string& user_id, const std::string& id) {
	return glab.send("meet.read", user_id, {.path = "/meet/" + id});
}

portus::Reply make_space(GlabFixture& glab, const std::string& user_id, const std::string& id) {
	return glab.send("meet.create", user_id, {.method = "POST", .path = "/meet/" + id});
}

portus::Reply start(GlabFixture& glab, const std::string& user_id, const char* mode) {
	const Json body = Json::object({{"mode", mode}, {"redirectUri", kGlabRedirectUri}});
	return glab.send("meet.oauth.start", user_id, {.method = "POST", .path = "/meet/oauth/start", .body = body.dump()});
}

portus::Reply complete(GlabFixture& glab, const std::string& user_id, const std::string& state) {
	const Json body = Json::object({{"state", state}, {"code", "the-code"}});
	return glab.send("meet.oauth.complete", user_id,
		{.method = "POST", .path = "/meet/oauth/complete", .body = body.dump()});
}

// The state of a connection that the user has begun.
std::string started_state(GlabFixture& glab, const std::string& user_id) {
	const portus::Reply started = start(glab, user_id, "creator");
	CHECK(started.status == 200);
	return query_value(json_of(started).at("url").as_string(), "state");
}

// Somebody whose Google account holds the spaces.
void add_host(GlabFixture& glab) {
	glab.tables->meet.main_organizer = "ae-admin";
	glab.meet.vault.tokens["ae-admin"] = google_token("ae-admin@example.com", true);
}

}

AEDILIS_TEST(a_delegation_shows_the_google_account_of_its_user_once) {
	GlabFixture glab;
	glab.meet.vault.tokens["owner"] = google_token("owner@example.com");
	const ApiCall call = glab.prepare("meet.status.read", "owner", {.path = "/meet/status"});
	const portus::Reply status = glab.deliver(call);
	CHECK(status.status == 200);
	CHECK(json_of(status).at("email").as_string() == "owner@example.com");
	CHECK(!json_of(status).at("isAdmin").as_bool());
	CHECK(is_refused(glab.deliver(call), 503, "current_delegation_unconfirmed"));
	CHECK(glab.meet.vault.requests == 1);
	// It is no login.
	ApiCall direct = without_header(call, "x-glab-booking-context");
	direct.path = "/status";
	CHECK(glab.meet.send("", direct).status == 401);
	glab.services->admin_ids.insert("owner");
	CHECK(json_of(glab.send("meet.status.read", "owner", {.path = "/meet/status"})).at("isAdmin").as_bool());
}

AEDILIS_TEST(glab_reaches_only_the_spaces_its_user_may_see) {
	GlabFixture glab;
	add_meeting(glab, kOwn, "owner", Visibility::Private);
	add_meeting(glab, kHidden, "other", Visibility::Private);
	add_meeting(glab, kOpen, "public-owner", Visibility::Public);
	CHECK(get_space(glab, "owner", kOwn).body == R"({"status":"none"})");
	CHECK(is_refused(get_space(glab, "owner", kHidden), 404, "会議が見つかりません"));
	CHECK(is_refused(make_space(glab, "owner", kHidden), 404, "会議が見つかりません"));
	CHECK(is_refused(make_space(glab, "owner", kOpen), 403, "この端末・アカウントには編集権限がありません"));
	glab.tables->rows.meetings.front().is_online_allowed = false;
	CHECK(is_refused(make_space(glab, "owner", kOwn), 409, "オンライン参加を有効にした会議で作成できます"));
	CHECK(glab.meet.google.calls.empty());
	CHECK(glab.meet.vault.requests == 0);
}

AEDILIS_TEST(glab_makes_a_space_for_a_meeting_and_for_an_event) {
	GlabFixture glab;
	add_host(glab);
	add_meeting(glab, kOwn, "owner", Visibility::Private);
	const portus::Reply meeting = make_space(glab, "owner", kOwn);
	CHECK(meeting.status == 200);
	CHECK(json_of(meeting).at("status").as_string() == "ready");
	CHECK(get_space(glab, "owner", kOwn).body == meeting.body);
	const portus::Reply event = glab.send("meet.external.create", "owner",
		{.method = "POST", .path = "/meet/external/glab-event/12"});
	CHECK(event.status == 200);
	CHECK(json_of(event).at("status").as_string() == "ready");
	CHECK(glab.meet.google.space_count() == 2);
}

AEDILIS_TEST(glab_connects_the_google_account_of_the_same_user_once) {
	GlabFixture glab;
	const portus::Reply started = start(glab, "owner", "creator");
	CHECK(started.status == 200);
	CHECK(header_values(started, "Set-Cookie").empty());
	const std::string url = json_of(started).at("url").as_string();
	CHECK(query_value(url, "redirect_uri") == kGlabRedirectUri);
	CHECK(query_value(url, "code_challenge_method") == "S256");
	CHECK(complete(glab, "other", query_value(url, "state")).status == 403);
	CHECK(glab.meet.vault.stored == 0);

	const std::string state = started_state(glab, "owner");
	const portus::Reply completed = complete(glab, "owner", state);
	CHECK(completed.status == 200);
	CHECK(completed.body == R"({"mode":"creator"})");
	CHECK(glab.meet.vault.stored == 1);
	CHECK(glab.meet.google.calls.size() == 2);
	CHECK(complete(glab, "owner", state).status == 403);
	CHECK(glab.meet.vault.stored == 1);
	CHECK(glab.meet.google.calls.size() == 2);
}

AEDILIS_TEST(glab_does_not_say_who_is_an_administrator) {
	GlabFixture glab;
	CHECK(is_refused(start(glab, "owner", "organizer"), 403, "管理者のみ設定できます"));
	glab.services->admin_ids.insert("owner");
	CHECK(start(glab, "owner", "organizer").status == 200);
}

AEDILIS_TEST(no_google_account_is_stored_after_glab_has_gone) {
	GlabFixture glab;
	const std::string state = started_state(glab, "owner");
	glab.meet.google.before_answer = [&glab](const GoogleCall&) { glab.disconnect(); };
	CHECK(is_refused(complete(glab, "owner", state), 408, "delegated_request_ended_or_invalid"));
	CHECK(glab.meet.vault.stored == 0);
	CHECK(glab.meet.google.calls.size() == 1);
}

AEDILIS_TEST(a_managed_meet_request_of_glab_needs_the_signature_of_the_groups) {
	GlabFixture glab;
	ApiCall call{.path = "/meet/status"};
	call.headers.emplace_back("x-glab-booking-context", "not.signed");
	CHECK(is_refused(glab.deliver(glab.authority.approve(call, aedilis::glab::kGlabPath, "meet.status.read", "owner")),
		503, "current_meet_operation_unconfirmed"));
	CHECK(glab.meet.vault.requests == 0);
	CHECK(glab.log->records().back().msg == "[glab] current_meet_operation_unconfirmed InvalidBookingContext");
}
