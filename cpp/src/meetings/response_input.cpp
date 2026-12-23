#include "meetings/response_input.hpp"

#include <algorithm>
#include <cstddef>

#include "meetings/body_fields.hpp"
#include "meetings/meeting_refusal.hpp"

namespace aedilis::meetings {

namespace {

constexpr std::size_t kMaxNameLength = 80;
constexpr std::size_t kMaxCommentLength = 2000;
constexpr std::size_t kMaxTopicLength = 2000;

bool read_default_online(const portus::Json& body) {
	const portus::Json* const value = body.find("defaultOnline");
	if (!value) return false;
	if (!value->is_bool()) throw MeetingRefusal(400, "基本ONLINEの値が不正です");
	return value->as_bool();
}

portus::Json read_online(const portus::Json& body, const std::vector<MeetingSlot>& slots) {
	const portus::Json* const value = body.find("online");
	if (!value) return portus::Json::object();
	for (const auto& [slot_id, is_online] : require_object(*value).members()) {
		if (!find_slot(slots, slot_id) || !is_online.is_bool()) {
			throw MeetingRefusal(400, "日程ごとのONLINEの値が不正です");
		}
	}
	return *value;
}

bool is_answer(const portus::Json& value) {
	const std::string& text = value.as_string();
	return text == "yes" || text == "maybe" || text == "no";
}

portus::Json read_answers(const portus::Json& given, const std::vector<MeetingSlot>& slots) {
	if (!std::ranges::all_of(given.members(),
			[&slots](const portus::Json::Member& answer) { return find_slot(slots, answer.first) != nullptr; })) {
		throw MeetingRefusal(400, "候補が変更されています。再読込してください");
	}
	portus::Json answers = portus::Json::object();
	for (const MeetingSlot& slot : slots) {
		const portus::Json& answer = given.at(slot.id);
		if (!is_answer(answer)) throw MeetingRefusal(400, "すべての候補に回答してください");
		answers.set(slot.id, answer);
	}
	return answers;
}

}

ResponseInput read_response_input(const portus::Json& body, const std::vector<MeetingSlot>& slots) {
	const portus::Json& fields = require_object(body);
	const portus::Json& given = require_object(fields.at("answers"));
	ResponseInput input;
	input.is_online_by_default = read_default_online(fields);
	input.online = read_online(fields, slots);
	input.answers = read_answers(given, slots);
	input.name = read_text(fields.at("name"), kMaxNameLength, TextRule::Required);
	input.comment = read_text(fields.at("comment"), kMaxCommentLength, TextRule::MayBeEmpty);
	input.topic = read_text(fields.at("topic"), kMaxTopicLength, TextRule::MayBeEmpty);
	return input;
}

}
