// Meetings through GLab (test/glab-meeting-target.test.ts; glab.md §9.2).
#include "glab/meeting_target.hpp"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "support/glab_fixture.hpp"
#include "support/meeting_samples.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using aedilis::booking_access::Visibility;
using portus::Json;

constexpr const char* kUnconfirmed = "current_meeting_operation_unconfirmed";

bool is_refused(const portus::Reply& reply, int status, std::string_view error) {
	return reply.status == status && error_of(reply) == error;
}

portus::Reply create(GlabFixture& glab, const std::string& user_id, const Json& body) {
	return glab.send("meetings.create", user_id, {.method = "POST", .path = "/meetings", .body = body.dump()});
}

// The ID of a new meeting of the user.
std::string add_meeting(GlabFixture& glab, const std::string& user_id, const char* visibility) {
	const portus::Reply created = create(glab, user_id, meeting_body_with("visibility", visibility));
	CHECK(created.status == 201);
	return json_of(created).at("id").as_string();
}

portus::Reply get(GlabFixture& glab, const std::string& user_id, const std::string& id) {
	return glab.send("meetings.read", user_id, {.path = "/meetings/" + id});
}

portus::Reply change(GlabFixture& glab, const std::string& user_id, const std::string& id, const char* title) {
	Json body = meeting_body_with("title", title);
	body.set("revision", 1);
	return glab.send("meetings.update", user_id, {.method = "PATCH", .path = "/meetings/" + id, .body = body.dump()});
}

bool lists(const portus::Reply& reply, const std::string& id) {
	const Json answer = json_of(reply);
	return std::ranges::any_of(answer.at("items").items(),
		[&id](const Json& item) { return item.at("id").as_string() == id; });
}

bool has_nothing_stored(const GlabFixture& glab) {
	return glab.tables->rows.meetings.empty() && glab.tables->rows.identities.empty()
		&& glab.tables->booking.rows.audiences.empty();
}

}

AEDILIS_TEST(glab_reads_the_meetings_its_user_may_see_now) {
	GlabFixture glab;
	const std::string own = add_meeting(glab, "owner", "private");
	const std::string hidden = add_meeting(glab, "other", "private");
	const std::string open = add_meeting(glab, "other", "public");
	const portus::Reply list = glab.send("meetings.list.read", "owner", {.path = "/meetings"});
	CHECK(list.status == 200);
	CHECK(lists(list, own));
	CHECK(lists(list, open));
	CHECK(!lists(list, hidden));
	const portus::Reply mine = glab.send("meetings.mine.read", "owner", {.path = "/meetings/mine"});
	CHECK(lists(mine, own));
	CHECK(!lists(mine, open));
	CHECK(is_refused(get(glab, "owner", hidden), 404, "会議が見つかりません"));
	CHECK(get(glab, "owner", open).status == 200);
	glab.tables->booking.rows.audiences[open] = audience_of(Visibility::Private);
	CHECK(get(glab, "owner", open).status == 404);
}

AEDILIS_TEST(glab_changes_only_the_meetings_of_its_user) {
	GlabFixture glab;
	const std::string id = add_meeting(glab, "other", "public");
	CHECK(is_refused(change(glab, "owner", id, "Taken over"), 403, "この端末・アカウントには編集権限がありません"));
	CHECK(glab.tables->meeting().revision == 1);
	CHECK(change(glab, "other", id, "Revised").status == 200);
	CHECK(glab.tables->meeting().title == "Revised");
}

AEDILIS_TEST(glab_creates_and_cancels_a_meeting_for_its_user) {
	GlabFixture glab;
	const std::vector<std::string> not_kept = {"no-store"};
	const portus::Reply created = create(glab, "owner", meeting_body_with("ownerUserId", "another"));
	CHECK(created.status == 201);
	CHECK(header_values(created, "Set-Cookie").empty());
	CHECK(header_values(created, "Cache-Control") == not_kept);
	CHECK(glab.tables->rows.identities.size() == 1);
	CHECK(glab.tables->rows.identities.front().user_id == "owner");
	const ApiCall cancel = glab.prepare("meetings.cancel", "owner", {.method = "DELETE",
		.path = "/meetings/" + json_of(created).at("id").as_string(), .body = R"({"revision":1})"});
	ApiCall other_bytes = cancel;
	other_bytes.body += " ";
	CHECK(is_refused(glab.deliver(other_bytes), 503, "current_delegation_unconfirmed"));
	CHECK(glab.tables->meeting().state == "open");
	CHECK(glab.deliver(cancel).status == 200);
	CHECK(glab.tables->meeting().state == "cancelled");
	CHECK(glab.deliver(cancel).status == 503);
}

AEDILIS_TEST(glab_takes_over_a_meeting_of_its_user_once) {
	GlabFixture glab;
	const std::string path = "/meetings/" + add_meeting(glab, "owner", "public");
	const auto choose = [&](const std::string& user_id) {
		const Json choice = Json::object({{"slotId", "slot-a"}, {"revision", glab.tables->meeting().revision}});
		return glab.send("meetings.glab-event.finalize", user_id,
			{.method = "POST", .path = path + "/glab-event/finalize", .body = choice.dump()});
	};
	CHECK(glab.send("meetings.finalize", "owner", {.method = "POST", .path = path + "/finalize",
		.body = R"({"slotId":"slot-a","revision":1})"}).status == 200);
	const portus::Reply first = choose("owner");
	CHECK(first.status == 200);
	CHECK(choose("owner").body == first.body);
	CHECK(choose("other").status == 403);
	CHECK(glab.send("meetings.glab-event.cancel", "owner",
		{.method = "POST", .path = path + "/glab-event/cancel"}).status == 200);
	CHECK(glab.tables->meeting().state == "cancelled");
}

AEDILIS_TEST(glab_changes_only_the_answer_of_its_user) {
	GlabFixture glab;
	const std::string path = "/meetings/" + add_meeting(glab, "owner", "public") + "/responses";
	CHECK(glab.send("meetings.response.create", "respondent",
		{.method = "POST", .path = path, .body = answer_body("Respondent").dump()}).status == 201);
	Json body = answer_body("Revised");
	body.set("revision", 1);
	const ApiCall call{.method = "PATCH", .path = path + "/" + glab.tables->response().id, .body = body.dump()};
	constexpr const char* kAction = "meetings.response.update";
	constexpr const char* kRefusal = "回答を編集する権限がありません";
	CHECK(is_refused(glab.send(kAction, "intruder", call), 403, kRefusal));
	CHECK(is_refused(glab.send(kAction, "owner", call), 403, kRefusal));
	CHECK(glab.send(kAction, "respondent", call).status == 200);
	CHECK(glab.tables->response().name == "Revised");
}

AEDILIS_TEST(a_refused_meeting_request_of_glab_leaves_nothing_behind) {
	GlabFixture glab;
	const ApiCall broken{.method = "POST", .path = "/meetings", .body = "{"};
	CHECK(is_refused(glab.send("meetings.create", "owner", broken), 400, "入力形式が不正です"));
	CHECK(has_nothing_stored(glab));
	CHECK(create(glab, "owner", meeting_body_with("title", "")).status == 400);
	CHECK(has_nothing_stored(glab));
}

AEDILIS_TEST(a_meeting_is_not_kept_when_glab_goes_before_the_end) {
	GlabFixture glab;
	const std::vector<std::string> not_kept = {"private, no-store"};
	glab.tables->on_change = [&glab] { glab.disconnect(); };
	const portus::Reply reply = create(glab, "owner", meeting_body());
	CHECK(is_refused(reply, 408, "delegated_request_ended_or_invalid"));
	CHECK(header_values(reply, "Cache-Control") == not_kept);
	CHECK(has_nothing_stored(glab));
}

AEDILIS_TEST(the_signature_of_glab_counts_until_the_end) {
	GlabFixture glab;
	glab.tables->on_change = [&glab] { glab.meetings.services->booking_context_secret = std::string(32, 'x'); };
	CHECK(is_refused(create(glab, "owner", meeting_body()), 503, kUnconfirmed));
	CHECK(glab.log->records().back().msg
		== "[glab] current_meeting_operation_unconfirmed InvalidBookingContext");
	CHECK(has_nothing_stored(glab));
}

AEDILIS_TEST(a_meeting_request_of_glab_must_be_utf_8) {
	GlabFixture glab;
	CHECK(is_refused(glab.send("meetings.create", "owner",
		{.method = "POST", .path = "/meetings", .body = "{\"title\":\"\xFF\"}"}), 503, kUnconfirmed));
	CHECK(has_nothing_stored(glab));
}

AEDILIS_TEST(glab_gets_no_details_of_a_failed_meeting_request) {
	GlabFixture glab;
	glab.tables->failing_text = "FROM meeting_identity";
	CHECK(is_refused(glab.send("meetings.list.read", "owner", {.path = "/meetings"}), 503, kUnconfirmed));
	CHECK(glab.log->records().back().msg == "[glab] current_meeting_operation_unconfirmed DatabaseError");
}
