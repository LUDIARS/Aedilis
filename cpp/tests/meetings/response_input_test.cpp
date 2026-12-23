// What an answer may contain (responseInput in validation.ts; meetings-core.md §7.1, §9).
#include "meetings/response_input.hpp"

#include <string>
#include <utility>

#include "support/meeting_samples.hpp"
#include "support/refusal.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::meetings;
using aedilis::testing::answer_body;
using portus::Json;

const std::vector<MeetingSlot> kSlots = {{"slot-a", "Room", {"a", "b"}}, {"slot-b", "Room", {"c", "d"}}};

Json answer_with(std::string key, Json value) {
	Json body = answer_body();
	body.set(std::move(key), std::move(value));
	return body;
}

std::string refusal(const Json& body) {
	return aedilis::testing::refusal_of([&body] { return read_response_input(body, kSlots); });
}

}

AEDILIS_TEST(an_answer_names_every_slot) {
	const ResponseInput input = read_response_input(answer_body(), kSlots);
	CHECK(input.name == "Guest");
	CHECK(input.answers.dump() == R"({"slot-a":"yes","slot-b":"maybe"})");
	CHECK(!input.is_online_by_default);
	CHECK(input.online.dump() == "{}");
	CHECK(refusal(answer_with("answers", Json::object())) == "400 すべての候補に回答してください");
	CHECK(refusal(answer_with("answers", Json::object({{"slot-a", "yes"}, {"slot-b", "perhaps"}})))
		== "400 すべての候補に回答してください");
	CHECK(refusal(answer_with("answers", Json())) == "400 入力形式が不正です");
}

AEDILIS_TEST(an_answer_to_an_unknown_slot_is_outdated) {
	CHECK(refusal(answer_with("answers", Json::object({{"slot-a", "yes"}, {"slot-b", "no"}, {"fake", "yes"}})))
		== "400 候補が変更されています。再読込してください");
}

AEDILIS_TEST(online_choices_are_booleans_for_known_slots) {
	Json body = answer_with("defaultOnline", true);
	body.set("online", Json::object({{"slot-a", false}}));
	const ResponseInput input = read_response_input(body, kSlots);
	CHECK(input.is_online_by_default);
	CHECK(input.online.dump() == R"({"slot-a":false})");
	CHECK(refusal(answer_with("online", Json::object({{"unknown", true}}))) == "400 日程ごとのONLINEの値が不正です");
	CHECK(refusal(answer_with("online", Json::object({{"slot-a", "true"}}))) == "400 日程ごとのONLINEの値が不正です");
	CHECK(refusal(answer_with("defaultOnline", "true")) == "400 基本ONLINEの値が不正です");
}

AEDILIS_TEST(an_answer_needs_a_name) {
	CHECK(refusal(answer_with("name", " ")) == "400 文字数・必須項目を確認してください（最大80文字）");
	CHECK(refusal(answer_with("comment", std::string(2001, 'x')))
		== "400 文字数・必須項目を確認してください（最大2000文字）");
}
