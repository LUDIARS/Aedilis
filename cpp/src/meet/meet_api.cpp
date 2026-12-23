#include "meet/meet_api.hpp"

#include <algorithm>
#include <stdexcept>
#include <string_view>
#include <utility>

#include "meet/google_http.hpp"
#include "meetings/meeting_refusal.hpp"
#include "portus/util.hpp"

namespace aedilis::meet {

namespace {

constexpr const char* kApiUrl = "https://meet.googleapis.com/v2";
constexpr std::string_view kCohost = "COHOST";
constexpr int kMaxMemberPages = 100;	// of 100 members each

// [A-Za-z0-9_-]+
bool is_resource_id(std::string_view text) {
	return !text.empty() && std::ranges::all_of(text, [](char c) {
		return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
	});
}

bool take_prefix(std::string_view& text, std::string_view prefix) {
	if (!text.starts_with(prefix)) return false;
	text.remove_prefix(prefix.size());
	return true;
}

bool is_space_name(std::string_view text) {
	return take_prefix(text, "spaces/") && is_resource_id(text);
}

bool is_member_name(std::string_view text, std::string_view space_name) {
	return take_prefix(text, space_name) && take_prefix(text, "/members/") && is_resource_id(text);
}

bool is_meeting_uri(std::string_view text) {
	return take_prefix(text, "https://meet.google.com/") && !text.empty()
		&& std::ranges::all_of(text, [](char c) { return (c >= 'a' && c <= 'z') || c == '-'; });
}

meetings::MeetingRefusal unusable_answer() {
	return {503, "Meet作成結果を確認できません"};
}

portus::Json moderated_and_transcribed() {
	const portus::Json transcription = portus::Json::object({{"autoTranscriptionGeneration", "ON"}});
	return portus::Json::object({{"config", portus::Json::object({
		{"moderation", "ON"},
		{"artifactConfig", portus::Json::object({{"transcriptionConfig", transcription}})},
	})}});
}

// The email address of a member, in lower case.
std::string email_of(const portus::Json& member) {
	const portus::Json& email = member.at("email");
	if (!email.is_string()) throw std::runtime_error("a Meet member without an email address");
	return portus::to_lower(email.as_string());
}

}

MeetApi::MeetApi(http::HttpCall call) : call_(std::move(call)) {}

GoogleSpace MeetApi::create_space(const std::string& token, const MeetOperation& operation) const {
	const portus::Json config = portus::Json::object({{"accessType", "RESTRICTED"}});
	const portus::Json made =
		send(token, {"POST", "/spaces", portus::Json::object({{"config", config}})}, operation);
	GoogleSpace space{made.at("name").as_string(), made.at("meetingUri").as_string()};
	if (!is_space_name(space.name) || !is_meeting_uri(space.uri)) throw unusable_answer();
	return space;
}

void MeetApi::configure_space(const std::string& token, const std::string& space_name,
	const std::optional<std::string>& cohost, const MeetOperation& operation) const {
	send(token, {"PATCH", "/" + space_name + "?updateMask=config.moderation,"
		"config.artifactConfig.transcriptionConfig.autoTranscriptionGeneration", moderated_and_transcribed()}, operation);
	if (!cohost) return;
	const std::optional<portus::Json> member = find_member(token, space_name, *cohost, operation);
	if (!member) {
		send(token, {"POST", "/" + space_name + "/members",
			portus::Json::object({{"email", *cohost}, {"role", kCohost}})}, operation);
		return;
	}
	if (member->at("role").as_string() == kCohost) return;
	const std::string& name = member->at("name").as_string();
	if (!is_member_name(name, space_name)) throw unusable_answer();	// it becomes part of the address
	send(token, {"PATCH", "/" + name + "?updateMask=role", portus::Json::object({{"role", kCohost}})}, operation);
}

// Always looked up before adding somebody: an earlier attempt may have added them and lost the answer.
std::optional<portus::Json> MeetApi::find_member(const std::string& token, const std::string& space_name,
	const std::string& email, const MeetOperation& operation) const {
	const std::string wanted = portus::to_lower(email);
	const std::string first_page = "/" + space_name + "/members?pageSize=100";
	std::string path = first_page;
	for (int page = 0; page < kMaxMemberPages; ++page) {
		const portus::Json answer = send(token, {"GET", path, std::nullopt}, operation);
		for (const portus::Json& member : answer.at("members").items()) {
			if (email_of(member) == wanted) return member;
		}
		const std::string& next = answer.at("nextPageToken").as_string();
		if (next.empty()) return std::nullopt;
		path = first_page + "&pageToken=" + portus::percent_encode_component(next);
	}
	throw meetings::MeetingRefusal(503, "Googleの応答を確認できませんでした");
}

portus::Json MeetApi::send(const std::string& token, const Call& call, const MeetOperation& operation) const {
	operation.assert_current();
	portus::FetchRequest request;
	request.method = call.method;
	request.headers = {{"authorization", "Bearer " + token}, {"content-type", "application/json"}};
	if (call.body) request.body = call.body->dump();
	return google_json(call_, kApiUrl + call.path, std::move(request), operation);
}

}
