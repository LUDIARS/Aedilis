#include "auth/token_verifier.hpp"

#include <utility>

namespace aedilis::auth {

namespace {

constexpr std::string_view kUserTokenKind = "user_for_project";
constexpr const char* kDefaultRole = "general";

std::optional<std::string> string_claim(const portus::Json& claims, std::string_view name) {
	const portus::Json& value = claims.at(name);
	if (!value.is_string()) return std::nullopt;
	return value.as_string();
}

}

std::optional<AuthIdentity> identity_from_claims(const portus::Json& claims, const UserIds& admin_ids) {
	if (string_claim(claims, "kind") != kUserTokenKind) return std::nullopt;
	std::optional<std::string> user_id = string_claim(claims, "sub");
	if (!user_id || user_id->empty()) return std::nullopt;
	AuthIdentity identity;
	identity.is_admin = admin_ids.contains(*user_id);
	identity.user_id = std::move(*user_id);
	identity.role = string_claim(claims, "role").value_or(kDefaultRole);
	identity.display_name = string_claim(claims, "displayName");
	identity.project_key = string_claim(claims, "projectKey");
	return identity;
}

TokenVerifier::TokenVerifier(std::shared_ptr<const portus::PasetoKeyRing> keys, std::string audience,
	UserIds admin_ids)
	: keys_(std::move(keys)), audience_(std::move(audience)), admin_ids_(std::move(admin_ids)) {}

std::optional<AuthIdentity> TokenVerifier::verify(std::string_view token, std::int64_t now_ms) const {
	portus::PasetoVerifyOptions options;
	options.now_ms = now_ms;
	options.audience = audience_;
	const std::optional<portus::PasetoVerified> verified = keys_->verify_any(token, options);
	if (!verified) return std::nullopt;
	return identity_from_claims(verified->payload, admin_ids_);
}

}
