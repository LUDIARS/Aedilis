#include "support/fake_authority.hpp"

#include <cstdint>
#include <stdexcept>
#include <utility>

#include "portus/util.hpp"

namespace aedilis::testing {

namespace {

using portus::Json;

constexpr std::int64_t kSessionLifetimeMs = 600'000;

Json metadata(const std::string& user_id, const std::string& expires_at) {
	return Json::object({
		{"user", Json::object(
			{{"id", user_id}, {"role", "general"}, {"displayName", "Organizer"}, {"email", Json()}})},
		{"projectKey", "aedilis"},
		{"expiresAt", expires_at},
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

FakeAuthority::FakeAuthority() : expires_at_(portus::iso_time(portus::now_ms() + kSessionLifetimeMs)) {}

cernere::AuthorityCall FakeAuthority::function() {
	return [this](std::string_view action, const Json& body) {
		calls_.push_back({std::string(action), body});
		Json result = answer(action, body);
		if (change_ && action == changed_action_) change_(result);
		return result;
	};
}

void FakeAuthority::add_grant(std::string token, std::string user_id) {
	grants_.insert_or_assign(std::move(token), Grant{std::move(user_id), "", false});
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
	const auto known = grants_.find(body.at("projectToken").as_string());
	require(known != grants_.end(), "unknown grant");
	Grant& grant = known->second;
	if (action == "revoke") {
		grant.is_revoked = true;
		return Json::object({{"revoked", true}});
	}
	require(!grant.is_revoked, "revoked");
	const std::string& binding = body.at("sessionBinding").as_string();
	if (action == "bind") {
		require(grant.binding.empty() || grant.binding == binding, "already bound");
		grant.binding = binding;
		return metadata(grant.user_id, expires_at_);
	}
	require(binding == grant.binding, "wrong session");
	if (action == "check") return metadata(grant.user_id, expires_at_);
	const std::string_view risk = risk_for(body.at("action").as_string());
	if (action == "authorize") {
		return Json::object({{"permit", std::string(43, 'p')}, {"expiresIn", 30}, {"risk", risk}});
	}
	require(action == "consume", "unclassified authority call");
	return Json::object({{"allowed", true}, {"requestId", body.at("requestId")}, {"risk", risk}});
}

}
