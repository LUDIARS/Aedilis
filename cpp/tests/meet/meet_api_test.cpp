// The Meet API (meet.md §4.2, §7.9).
#include "meet/meet_api.hpp"

#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "support/fake_google.hpp"
#include "support/refusal.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::meet;
using aedilis::testing::FakeGoogle;
using aedilis::testing::fetch_answer;
using aedilis::testing::refusal_of;
using portus::Json;

const std::string kSpace = "spaces/space-1";

void configure(const aedilis::http::HttpCall& call, const std::optional<std::string>& cohost) {
	MeetApi(call).configure_space("token", kSpace, cohost, MeetOperation{});
}

std::string refusal_to_space(const char* name, const char* uri) {
	const std::string body = Json::object({{"name", name}, {"meetingUri", uri}}).dump();
	return refusal_of([&] {
		return MeetApi([&](const std::string&, const portus::FetchRequest&) { return fetch_answer(200, body); })
			.create_space("token", MeetOperation{});
	});
}

Json member(const std::string& name, const std::string& email, const std::string& role) {
	return Json::object({{"name", kSpace + "/members/" + name}, {"email", email}, {"role", role}});
}

}

AEDILIS_TEST(a_space_is_made_for_invited_people) {
	FakeGoogle google;
	const GoogleSpace space = MeetApi(google.function()).create_space("token", MeetOperation{});
	CHECK(space.name == kSpace);
	CHECK(space.uri == "https://meet.google.com/abc-x");
	const portus::FetchRequest& request = google.calls.front().request;
	CHECK(request.body == R"({"config":{"accessType":"RESTRICTED"}})");
	CHECK((request.headers
		== portus::HeaderList{{"authorization", "Bearer token"}, {"content-type", "application/json"}}));
}

AEDILIS_TEST(a_space_must_look_like_one) {
	constexpr const char* kUnusable = "503 Meet作成結果を確認できません";
	CHECK(refusal_to_space("spaces/a_B-1", "https://meet.google.com/abc-defg-hij").empty());
	CHECK(refusal_to_space("spaces/", "https://meet.google.com/abc") == kUnusable);
	CHECK(refusal_to_space("spaces/a/b", "https://meet.google.com/abc") == kUnusable);
	CHECK(refusal_to_space("spaces/a", "https://meet.google.com/") == kUnusable);
	CHECK(refusal_to_space("spaces/a", "https://meet.google.com.evil.example/abc") == kUnusable);
	CHECK(refusal_to_space("spaces/a", "https://meet.google.com/ABC") == kUnusable);
}

AEDILIS_TEST(a_space_is_moderated_and_transcribed) {
	FakeGoogle google;
	configure(google.function(), std::nullopt);
	CHECK(google.calls.size() == 1);
	CHECK(google.calls.front().name == "PATCH https://meet.googleapis.com/v2/spaces/space-1?updateMask=config.moderation,"
		"config.artifactConfig.transcriptionConfig.autoTranscriptionGeneration");
	CHECK(google.calls.front().request.body == R"({"config":{"moderation":"ON","artifactConfig":)"
		R"({"transcriptionConfig":{"autoTranscriptionGeneration":"ON"}}}})");
}

AEDILIS_TEST(a_cohost_is_added_once) {
	FakeGoogle google;
	configure(google.function(), "creator@gmail.com");
	CHECK(google.steps() == "PATCH:space-1 GET:members POST:members");
	CHECK(google.calls.back().request.body == R"({"email":"creator@gmail.com","role":"COHOST"})");
	google.calls.clear();
	configure(google.function(), "Creator@Gmail.com");
	CHECK(google.steps() == "PATCH:space-1 GET:members");
}

AEDILIS_TEST(a_member_becomes_a_cohost) {
	FakeGoogle google;
	google.members = {member("one", "other@gmail.com", "COHOST"), member("two", "creator@gmail.com", "VIEWER")};
	configure(google.function(), "creator@gmail.com");
	CHECK(google.calls.back().name == "PATCH https://meet.googleapis.com/v2/spaces/space-1/members/two?updateMask=role");
	CHECK(google.calls.back().request.body == R"({"role":"COHOST"})");
}

AEDILIS_TEST(a_member_name_must_fit_into_an_address) {
	FakeGoogle google;
	for (const char* const name : {"spaces/other/members/two", "spaces/space-1/members/../x", "two"}) {
		google.members = {Json::object({{"name", name}, {"email", "creator@gmail.com"}, {"role", "VIEWER"}})};
		CHECK(refusal_of([&] {
			configure(google.function(), "creator@gmail.com");
			return 0;
		}) == "503 Meet作成結果を確認できません");
	}
	google.members = {Json::object({{"name", "two"}})};
	CHECK_THROWS_MESSAGE(configure(google.function(), "creator@gmail.com"), std::runtime_error,
		"a Meet member without an email address");
}

AEDILIS_TEST(every_page_of_members_is_read) {
	std::vector<std::string> pages;
	const auto call = [&pages](const std::string& url, const portus::FetchRequest& request) {
		if (request.method != "GET") return fetch_answer(200, "{}");
		pages.push_back(url.substr(url.find('?')));
		if (pages.size() == 1) return fetch_answer(200, R"({"nextPageToken":"a/b"})");
		const Json found = Json::object({{"members", Json::array({member("two", "creator@gmail.com", "COHOST")})}});
		return fetch_answer(200, found.dump());
	};
	configure(call, "creator@gmail.com");
	CHECK((pages == std::vector<std::string>{"?pageSize=100", "?pageSize=100&pageToken=a%2Fb"}));
}

AEDILIS_TEST(an_endless_member_list_is_given_up) {
	int pages = 0;
	const std::string refusal = refusal_of([&pages] {
		configure([&pages](const std::string&, const portus::FetchRequest& request) {
			if (request.method == "GET") ++pages;
			return fetch_answer(200, R"({"nextPageToken":"again"})");
		}, "creator@gmail.com");
		return 0;
	});
	CHECK(refusal == "503 Googleの応答を確認できませんでした");
	CHECK(pages == 100);
}
