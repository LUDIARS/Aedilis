// The lists of recorded attendances (checkin.md §2.6, §2.7, §7.14, §9.7).
#include "checkin/attendance_lists.hpp"

#include <stdexcept>
#include <string>
#include <utility>

#include "checkin/attendance_store.hpp"
#include "support/checkin_fixture.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::checkin;
using aedilis::testing::CheckinFixture;
using portus::Json;

void record(const CheckinFixture& fixture, std::string user_id, std::int64_t checked_in_at,
	CheckinMethod method = CheckinMethod::Passkey) {
	NewAttendance attendance;
	attendance.nonce = user_id + std::to_string(checked_in_at);
	attendance.user_id = std::move(user_id);
	attendance.facility_id = "room-101";
	attendance.lan_id = "lan-1";
	attendance.checked_in_at = checked_in_at;
	attendance.method = method;
	CHECK(insert_attendance(*fixture.tables, attendance, 1).has_value());
}

Json ask(const aedilis::auth::AuthenticatedHandler& handler, std::string target, std::string user_id = "admin") {
	portus::RequestContext ctx;
	ctx.method = "GET";
	ctx.target = std::move(target);
	aedilis::auth::AuthIdentity caller;
	caller.user_id = std::move(user_id);
	const portus::Reply reply = handler(ctx, caller);
	CHECK(reply.status == 200);
	return Json::parse(reply.body);
}

// "user:time user:time …"
std::string listed(const CheckinFixture& fixture, const std::string& query) {
	std::string joined;
	const Json answer = ask(list_all_attendance(fixture.services), "/api/checkin" + query);
	for (const Json& item : answer.at("items").items()) {
		if (!joined.empty()) joined += " ";
		joined += item.at("user_id").as_string() + ":" + item.at("checked_in_at").dump();
	}
	return joined;
}

}

AEDILIS_TEST(own_attendance_is_listed) {
	const CheckinFixture fixture;
	record(fixture, "alice", 1000);
	record(fixture, "alice", 2000);
	record(fixture, "bob", 3000);
	const Json answer = ask(list_own_attendance(fixture.tables), "/api/checkin/mine", "alice");
	CHECK(answer.at("items").items().size() == 2);
	CHECK(answer.at("items").items().front().at("checked_in_at") == Json(2000));
	CHECK(ask(list_own_attendance(fixture.tables), "/api/checkin/mine", "carol").dump() == R"({"items":[]})");
}

AEDILIS_TEST(all_attendance_is_filtered_by_the_query) {
	const CheckinFixture fixture;
	record(fixture, "early", -1);
	record(fixture, "alice", 1000);
	record(fixture, "bob", 2000);
	CHECK(listed(fixture, "") == "bob:2000 alice:1000 early:-1");
	CHECK(listed(fixture, "?facility=room-101&from=1000&to=2000") == "alice:1000");
	CHECK(listed(fixture, "?facility=room-b").empty());
	CHECK(listed(fixture, "?facility=") == "bob:2000 alice:1000 early:-1");
	// Number('') is 0, and what is no number is ignored.
	CHECK(listed(fixture, "?from=") == "bob:2000 alice:1000");
	CHECK(listed(fixture, "?from=yesterday&to=1e400") == "bob:2000 alice:1000 early:-1");
	CHECK(listed(fixture, "?from=0x7d0") == "bob:2000");
	// The first of several counts.
	CHECK(listed(fixture, "?from=2000&from=0") == "bob:2000");
}

AEDILIS_TEST(all_attendance_refuses_times_that_are_not_int8) {
	const CheckinFixture fixture;
	for (const char* const query : {"?from=1.5", "?to=1e19", "?to=-1e19"}) {
		CHECK_THROWS_MESSAGE(ask(list_all_attendance(fixture.services), std::string("/api/checkin") + query),
			std::range_error, "time parameter is not an int8");
	}
	CHECK(listed(fixture, "?from=-9223372036854775808&to=1e18").empty());
}

AEDILIS_TEST(all_attendance_shows_profiles_and_the_policy) {
	CheckinFixture fixture;
	record(fixture, "alice", 2000);
	record(fixture, "bob", 1000, CheckinMethod::StaffOverride);
	fixture.services.policy.passkey_streak_warning = 7;
	fixture.tables->streaks = R"([{"userId":"alice","days":9}])";
	fixture.services.ask_cernere = [](std::string_view, std::string_view, const Json& payload) -> Json {
		if (payload.at("userId").as_string() == "bob") return Json::object();
		return Json::object({{"department_name", "ゲーム学部"}, {"grade", 2}, {"name", "Alice"}});
	};
	const Json answer = ask(list_all_attendance(fixture.services), "/api/checkin");
	const Json::Array& items = answer.at("items").items();
	CHECK(items.size() == 2);
	if (items.size() != 2) return;
	CHECK(items.front().at("vantanProfile").dump()
		== R"({"departmentName":"ゲーム学部","grade":2,"name":"Alice","desiredJob":null})");
	CHECK(items.back().find("vantanProfile") && items.back().at("vantanProfile").is_null());
	CHECK(answer.at("policy").dump()
		== R"({"staffOverrideCount":1,"passkeyOnlyStreakUsers":[{"userId":"alice","days":9}]})");
	CHECK(fixture.tables->asked_streak_days == 7);
}
