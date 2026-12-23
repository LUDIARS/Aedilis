#include "support/fake_authority.hpp"

#include <cstdint>
#include <stdexcept>
#include <utility>

#include "portus/util.hpp"

namespace aedilis::testing {

namespace {

using portus::Json;

constexpr std::int64_t kSessionLifetimeMs = 600'000;

Json metadata() {
	return Json::object({
		{"user", Json::object(
			{{"id", "cr-organizer"}, {"role", "general"}, {"displayName", "Organizer"}, {"email", Json()}})},
		{"projectKey", "aedilis"},
		{"expiresAt", portus::iso_time(portus::now_ms() + kSessionLifetimeMs)},
	});
}

std::string_view risk_for(std::string_view action) {
	if (action == "meetings.facilities.read") return "read";
	return action.ends_with(".read") ? "sensitive_read" : "important";
}

void require(bool condition, const char* reason) {
	if (!condition) throw std::runtime_error(reason);
}

}

cernere::AuthorityCall FakeAuthority::function() {
	return [this](std::string_view action, const Json& body) {
		calls_.push_back({std::string(action), body});
		Json result = answer(action, body);
		if (change_ && action == changed_action_) change_(result);
		return result;
	};
}

void FakeAuthority::override_answer(std::string action, std::function<void(Json& answer)> change) {
	changed_action_ = std::move(action);
	change_ = std::move(change);
}

std::vector<std::string> FakeAuthority::actions() const {
	std::vector<std::string> names;
	for (const Call& call : calls_) names.push_back(call.action);
	return names;
}

Json FakeAuthority::answer(std::string_view action, const Json& body) {
	require(body.at("projectToken").as_string() == "project-token", "unknown grant");
	if (action == "revoke") {
		is_revoked_ = true;
		return Json::object({{"revoked", true}});
	}
	require(!is_revoked_, "revoked");
	const std::string& binding = body.at("sessionBinding").as_string();
	if (action == "bind") {
		require(binding_.empty() || binding_ == binding, "already bound");
		binding_ = binding;
		return metadata();
	}
	require(binding == binding_, "wrong session");
	if (action == "check") return metadata();
	const std::string_view risk = risk_for(body.at("action").as_string());
	if (action == "authorize") {
		return Json::object({{"permit", std::string(43, 'p')}, {"expiresIn", 30}, {"risk", risk}});
	}
	require(action == "consume", "unclassified authority call");
	return Json::object({{"allowed", true}, {"requestId", body.at("requestId")}, {"risk", risk}});
}

}
