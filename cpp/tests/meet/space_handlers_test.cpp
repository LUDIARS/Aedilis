// The spaces of meetings and of GLab's events (meet.md §2.5–§2.8, §9.3, §9.4-1, §9.4-5).
#include "meet/space_handlers.hpp"

#include <optional>
#include <string>
#include <string_view>

#include "support/meet_fixture.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using aedilis::booking_access::BookingGroup;
using aedilis::booking_access::GroupKind;
using aedilis::booking_access::Visibility;
using portus::Json;

const Json kMembership = Json::array({organization("org-1", "GLab")});

bool is_refused(const portus::Reply& reply, int status, std::string_view sentence) {
	return reply.status == status && error_of(reply) == sentence;
}

// The meeting "poll" of "creator", and hosts for Aedilis ("ae-admin") and for org-1 ("owner").
void prepare(MeetFixture& service) {
	service.add_meeting("poll", "creator");
	service.tables->meet.main_organizer = "ae-admin";
	service.tables->meet.organizers["org-1"] = "owner";
	service.vault.tokens["ae-admin"] = google_token("ae-admin@example.com", true);
	service.vault.tokens["owner"] = google_token("owner@example.com", true);
	service.vault.tokens["creator"] = google_token("creator@gmail.com");
}

}

AEDILIS_TEST(the_owner_gets_a_space_for_a_meeting) {
	MeetFixture service;
	prepare(service);
	CHECK(service.get("creator", "/poll").body == R"({"status":"none"})");
	const std::string ready = R"({"status":"ready","url":"https://meet.google.com/abc-x"})";
	CHECK(service.post("creator", "/poll", Json::object()).body == ready);
	CHECK(service.get("somebody", "/poll").body == ready);	// the meeting is public
	CHECK(service.tables->meet.spaces.size() == 1);
	const aedilis::meet::StoredSpace& space = service.tables->meet.spaces.begin()->second;
	CHECK(space.organizer_id == "ae-admin");
	CHECK(space.creator_id == "creator");
	CHECK(is_refused(service.post("outsider", "/poll", Json::object()), 403,
		"この端末・アカウントには編集権限がありません"));
	CHECK(is_refused(service.post("creator", "/missing", Json::object()), 404, "会議が見つかりません"));
	CHECK(is_refused(service.get("creator", "/missing"), 404, "会議が見つかりません"));
}

AEDILIS_TEST(a_private_meeting_hides_its_space) {
	MeetFixture service;
	prepare(service);
	service.tables->booking.rows.audiences["poll"] = {Visibility::Private, std::nullopt};
	CHECK(is_refused(service.get("outsider", "/poll"), 404, "会議が見つかりません"));
	CHECK(service.get("creator", "/poll").status == 200);
}

AEDILIS_TEST(a_space_needs_an_online_meeting_that_takes_place) {
	MeetFixture service;
	prepare(service);
	constexpr const char* kNotOnline = "オンライン参加を有効にした会議で作成できます";
	service.tables->rows.meetings.front().is_online_allowed = false;
	CHECK(is_refused(service.post("creator", "/poll", Json::object()), 409, kNotOnline));
	service.tables->rows.meetings.front().is_online_allowed = true;
	CHECK(service.post("creator", "/poll", Json::object()).status == 200);
	service.tables->rows.meetings.front().state = aedilis::meetings::kMeetingCancelled;
	CHECK(is_refused(service.post("creator", "/poll", Json::object()), 409, kNotOnline));
	CHECK(service.get("creator", "/poll").body == R"({"status":"cancelled"})");
}

AEDILIS_TEST(our_page_needs_the_google_account_of_the_creator) {
	MeetFixture service;
	prepare(service);
	service.vault.tokens.erase("creator");
	CHECK(is_refused(service.post("creator", "/poll", Json::object()), 409, "Googleアカウントを確認してください"));
	CHECK(service.post_from_glab("creator", kMembership, "/poll", Json::object()).status == 200);
}

AEDILIS_TEST(a_meeting_of_an_organization_is_hosted_by_it) {
	MeetFixture service;
	prepare(service);
	service.tables->booking.rows.audiences["poll"] =
		{Visibility::Internal, BookingGroup{GroupKind::Organization, "org-1", "GLab"}};
	CHECK(service.post("creator", "/poll", Json::object()).status == 200);
	CHECK(service.tables->meet.spaces.begin()->second.organizer_id == "owner");
}

AEDILIS_TEST(glab_holds_events_with_a_space) {
	MeetFixture service;
	prepare(service);
	const Json for_org = Json::object({{"organizationId", "org-1"}});
	const portus::Reply first = service.post_from_glab("creator", kMembership, "/external/glab-event/42", for_org);
	CHECK(first.body == R"({"status":"ready","url":"https://meet.google.com/abc-x"})");
	CHECK(service.post_from_glab("creator", kMembership, "/external/glab-event/43", Json::object()).status == 200);
	const auto host_of = [&service](const char* id) {
		return service.tables->meet.spaces.at({aedilis::meet::SpaceKind::GlabEvent, id}).organizer_id;
	};
	CHECK(host_of("42") == "owner");
	CHECK(host_of("43") == "ae-admin");
	// GLab decides who may ask again.
	CHECK(service.post_from_glab("other", kMembership, "/external/glab-event/42", for_org).body == first.body);
	CHECK(service.google.space_count() == 2);
	CHECK(service.send_from_glab("other", kMembership, {.path = "/external/glab-event/42"}).body == first.body);
	CHECK(service.send_from_glab("other", kMembership, {.path = "/external/glab-event/44"}).body
		== R"({"status":"none"})");
}

AEDILIS_TEST(events_are_reached_only_through_glab) {
	MeetFixture service;
	prepare(service);
	constexpr const char* kNotFromGlab = "GLabからの依頼を確認できません";
	CHECK(is_refused(service.get("creator", "/external/glab-event/42"), 403, kNotFromGlab));
	CHECK(is_refused(service.post("creator", "/external/glab-event/42", Json::object()), 403, kNotFromGlab));
	constexpr const char* kNoEvent = "予定が見つかりません";
	for (const std::string& path : {std::string("/external/other/42"), std::string("/external/glab-event/4.2"),
		"/external/glab-event/" + std::string(101, '4')}) {
		CHECK(is_refused(service.send_from_glab("creator", kMembership, {.path = path}), 404, kNoEvent));
	}
}

AEDILIS_TEST(an_event_is_held_for_an_organization_of_the_caller) {
	MeetFixture service;
	prepare(service);
	for (const Json& id : {Json("org-2"), Json(), Json(1)}) {
		CHECK(is_refused(service.post_from_glab("creator", kMembership, "/external/glab-event/42",
			Json::object({{"organizationId", id}})), 403, "所属する組織を選んでください"));
	}
	const Json team = Json::array({Json::object({{"kind", "team"}, {"id", "org-1"}, {"name", "Team"}})});
	CHECK(service.post_from_glab("creator", team, "/external/glab-event/42",
		Json::object({{"organizationId", "org-1"}})).status == 403);
	CHECK(service.tables->meet.spaces.empty());
}
