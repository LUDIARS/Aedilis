#pragma once
// Cernere as the keeper of Google tokens.
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>

#include "cernere/project_requests.hpp"
#include "portus/json.hpp"
#include "portus/util.hpp"
#include "support/test.hpp"

namespace aedilis::testing {

// The token of an account that is good for an hour. A host's may make spaces.
[[nodiscard]] inline portus::Json google_token(std::string_view email, bool is_host = false) {
	constexpr std::int64_t kHourMs = 3'600'000;
	return portus::Json::object({
		{"accessToken", "secret-access"},
		{"refreshToken", "secret-refresh"},
		{"expiresAt", portus::iso_time(portus::now_ms() + kHourMs)},
		{"tokenType", "Bearer"},
		{"scope", "openid email"},
		{"metadata", portus::Json::object({
			{"email", email},
			{"subject", "subject of " + std::string(email)},
			{"emailVerified", true},
			{"meetOrganizer", is_host},
		})},
	});
}

class GoogleTokenVault {
public:
	// Refers to this object.
	[[nodiscard]] cernere::ProjectRequest function() {
		return [this](std::string_view module, std::string_view action, const portus::Json& payload) {
			++requests;
			CHECK(module == "managed_project");
			CHECK(payload.at("provider").as_string() == "google");
			if (is_down) throw cernere::ProjectRequestError("not connected");
			return action == "store_oauth_token" ? store(payload) : find(payload);
		};
	}

	std::map<std::string, portus::Json> tokens;	// by user
	int requests = 0;
	int stored = 0;
	bool is_down = false;

private:
	[[nodiscard]] portus::Json find(const portus::Json& payload) const {
		const auto found = tokens.find(payload.at("userId").as_string());
		return found == tokens.end() ? portus::Json::object() : found->second;
	}

	portus::Json store(const portus::Json& payload) {
		++stored;
		portus::Json token = portus::Json::object();
		for (const auto& [name, value] : payload.members()) {
			if (name != "userId" && name != "provider") token.set(name, value);
		}
		tokens[payload.at("userId").as_string()] = std::move(token);
		return portus::Json::object();
	}
};

}
