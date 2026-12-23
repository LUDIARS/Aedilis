#pragma once
// Logs people in with tokens that are valid now.
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

#include "auth/token_verifier.hpp"
#include "portus/json.hpp"
#include "portus/util.hpp"
#include "support/paseto_signer.hpp"

namespace aedilis::testing {

class Login {
public:
	explicit Login(auth::UserIds admins = {}) {
		auto keys = std::make_shared<portus::PasetoKeyRing>();
		keys->merge({{"current", signer_.public_key()}});
		verifier = std::make_shared<const auth::TokenVerifier>(std::move(keys), kAudience, std::move(admins));
	}

	// The value of the Authorization header.
	[[nodiscard]] std::string authorization(const std::string& user_id, portus::Json display_name = {},
		portus::Json project_key = {}) const {
		constexpr std::int64_t kHour = 3'600'000;
		const std::int64_t now = portus::now_ms();
		return "Bearer " + signer_.sign(portus::Json::object({
			{"kind", "user_for_project"},
			{"sub", user_id},
			{"displayName", std::move(display_name)},
			{"projectKey", std::move(project_key)},
			{"aud", kAudience},
			{"iat", portus::iso_time(now - kHour)},
			{"exp", portus::iso_time(now + kHour)},
		}));
	}

	std::shared_ptr<const auth::TokenVerifier> verifier;

private:
	static constexpr const char* kAudience = "https://ae.example";

	PasetoSigner signer_;
};

}
