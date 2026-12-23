// The profiles next to the attendance records (checkin.md §4.2).
#include "checkin/student_profiles.hpp"

#include <atomic>
#include <chrono>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <thread>

#include "support/memory_log_sink.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::checkin;
using portus::Json;

}

AEDILIS_TEST(student_profiles_of_the_people_who_have_one) {
	const aedilis::cernere::ProjectRequest ask = [](std::string_view, std::string_view, const Json& payload) {
		const std::string& user_id = payload.at("userId").as_string();
		if (user_id == "nobody") return Json::object();
		return Json::object({{"name", "Name of " + user_id}, {"grade", 2}});
	};
	const StudentProfiles profiles = find_student_profiles(ask, {"a", "b", "nobody"}, portus::Logger());
	CHECK(profiles.size() == 2);
	CHECK(profiles.contains("a") && profiles.at("a").name == "Name of a");
	CHECK(profiles.contains("b") && profiles.at("b").grade == 2);
}

AEDILIS_TEST(student_profile_failure_leaves_out_only_that_person) {
	const auto sink = std::make_shared<aedilis::testing::MemoryLogSink>();
	const aedilis::cernere::ProjectRequest ask = [](std::string_view, std::string_view, const Json& payload) -> Json {
		if (payload.at("userId").as_string() == "a") throw aedilis::cernere::ProjectRequestError("not connected");
		return Json::object({{"name", "B"}});
	};
	const StudentProfiles profiles =
		find_student_profiles(ask, {"a", "b"}, portus::Logger("app", portus::LogLevel::Info, {sink}));
	CHECK(profiles.size() == 1 && profiles.contains("b"));
	CHECK(sink->records().size() == 1);
	CHECK(sink->records().front().msg == "[aedilis] vantan_user profile lookup failed for a: not connected");
}

AEDILIS_TEST(student_profiles_are_asked_for_a_few_at_a_time) {
	std::atomic<int> running = 0;
	std::atomic<int> most = 0;
	std::atomic<int> asked = 0;
	const aedilis::cernere::ProjectRequest ask = [&](std::string_view, std::string_view, const Json&) {
		const int now = ++running;
		int seen = most.load();
		while (seen < now && !most.compare_exchange_weak(seen, now)) {}
		++asked;
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
		--running;
		return Json::object();
	};
	std::set<std::string> user_ids;
	for (int i = 0; i < 20; ++i) user_ids.insert(std::to_string(i));
	static_cast<void>(find_student_profiles(ask, user_ids, portus::Logger(), {.max_concurrent = 4}));
	CHECK(asked == 20);
	CHECK(most <= 4);
}

AEDILIS_TEST(student_profiles_stop_when_the_time_is_over) {
	const auto sink = std::make_shared<aedilis::testing::MemoryLogSink>();
	std::atomic<int> asked = 0;
	const aedilis::cernere::ProjectRequest ask = [&asked](std::string_view, std::string_view, const Json&) {
		++asked;
		std::this_thread::sleep_for(std::chrono::milliseconds(20));
		return Json::object();
	};
	static_cast<void>(find_student_profiles(ask, {"a", "b", "c"}, portus::Logger("app", portus::LogLevel::Info, {sink}),
		{.max_concurrent = 1, .time_to_start = std::chrono::milliseconds(5)}));
	CHECK(asked == 1);
	CHECK(sink->records().size() == 1);
	CHECK(sink->records().front().msg == "[aedilis] vantan_user profile lookup ran out of time for 2 users");
}
