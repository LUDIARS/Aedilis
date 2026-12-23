// Which identities a request acts as (test/meeting-scoped-identity.test.ts).
#include "meetings/actor_resolution.hpp"

#include <string>

#include "meetings/device_store.hpp"
#include "meetings/meeting_cookies.hpp"
#include "portus/util.hpp"
#include "support/booking_assertion.hpp"
#include "support/login.hpp"
#include "support/meeting_tables.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using aedilis::auth::AuthIdentity;
using aedilis::booking_access::RouteIdentities;
using aedilis::meetings::MeetingActor;

constexpr const char* kMeetingId = "7395f8d0-a6b6-4c44-808b-24e3073dc777";

AuthIdentity user(std::string id, std::string project = "aedilis") {
	return {.user_id = std::move(id), .role = "general", .display_name = {}, .project_key = std::move(project)};
}

class ActorUnderTest {
public:
	ActorUnderTest() {
		tables.rows.identities = {{.id = "scoped-owner", .user_id = "scoped"},
			{.id = "generic-owner", .user_id = "generic"}, {.id = "browser"}};
	}

	MeetingActor resolve(const std::string& path, const RouteIdentities& identities) {
		portus::RequestContext ctx;
		ctx.method = "GET";
		ctx.path = path;
		ctx.target = path;
		ctx.params = portus::Json::object({{"id", kMeetingId}});
		if (!cookie.empty()) ctx.headers.add("cookie", cookie);
		return aedilis::meetings::resolve_actor(tables, ctx, identities, *login.verifier, kContextSecret);
	}

	void add_device(std::string_view name, const std::string& owner_id) {
		cookie = std::string(name) + "="
			+ aedilis::meetings::add_device(tables, owner_id, std::chrono::seconds(60), portus::now_ms());
	}

	MeetingTables tables;
	Login login;
	std::string cookie;
};

}

AEDILIS_TEST(the_meetings_know_their_own_login_only) {
	ActorUnderTest test;
	const MeetingActor anonymous = test.resolve("/api/meetings/private", {.authenticated = user("generic"), .meeting = {}});
	CHECK(!anonymous.user_id());
	CHECK(!anonymous.current());
	const MeetingActor scoped =
		test.resolve("/api/meetings/private", {.authenticated = user("generic"), .meeting = user("scoped")});
	CHECK(scoped.user_id() == "scoped");
	CHECK(scoped.current() && scoped.current()->id == "scoped-owner");
}

AEDILIS_TEST(managed_meet_knows_the_general_login) {
	ActorUnderTest test;
	const MeetingActor actor = test.resolve("/api/meet/poll", {.authenticated = user("generic"), .meeting = {}});
	CHECK(actor.user_id() == "generic");
	CHECK(actor.current() && actor.current()->id == "generic-owner");
	// A login to another project is none here.
	CHECK(!test.resolve("/api/meet/poll", {.authenticated = user("generic", "other"), .meeting = {}}).user_id());
}

AEDILIS_TEST(an_unlinked_browser_is_added_to_the_user) {
	ActorUnderTest test;
	test.add_device(aedilis::meetings::kDeviceCookie, "browser");
	const MeetingActor guest = test.resolve("/api/meetings/private", {});
	CHECK(!guest.user_id());
	CHECK(guest.owns("browser"));
	const MeetingActor scoped = test.resolve("/api/meetings/private", {.authenticated = {}, .meeting = user("scoped")});
	CHECK(scoped.identities.size() == 2);
	CHECK(scoped.current() && scoped.current()->id == "scoped-owner");
}

AEDILIS_TEST(a_linked_browser_counts_only_with_the_login) {
	ActorUnderTest test;
	test.add_device(aedilis::meetings::kDeviceCookie, "generic-owner");
	CHECK(!test.resolve("/api/meetings/private", {}).current());
	const MeetingActor scoped = test.resolve("/api/meetings/private", {.authenticated = {}, .meeting = user("scoped")});
	CHECK(!scoped.owns("generic-owner"));
}

AEDILIS_TEST(a_discord_participant_acts_in_the_meeting_without_a_user) {
	ActorUnderTest test;
	test.tables.rows.respondents.push_back(
		{.meeting_id = kMeetingId, .owner_id = "browser", .member = {"123456789012345678", "guild", "Member"}});
	test.add_device(aedilis::meetings::kDiscordCookie, "browser");
	const MeetingActor guest = test.resolve("/api/meetings/any", {});
	CHECK(!guest.user_id());
	CHECK(guest.identities.size() == 1);
	CHECK(guest.discord_name == "Member");
	// With a meeting session the user comes first.
	const MeetingActor scoped = test.resolve("/api/meetings/any", {.authenticated = {}, .meeting = user("scoped")});
	CHECK(scoped.user_id() == "scoped");
	CHECK(!scoped.discord_name);
}
