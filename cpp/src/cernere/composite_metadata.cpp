#include "cernere/composite_metadata.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>

#include "cernere/composite_error.hpp"
#include "portus/crypto.hpp"
#include "portus/text.hpp"

namespace aedilis::cernere {

namespace {

constexpr std::size_t kCapabilityLength = 43;

bool is_base64url_character(char c) noexcept {
	return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
}

}

std::string_view to_text(ServiceOperationRisk risk) noexcept {
	switch (risk) {
	case ServiceOperationRisk::Read: return "read";
	case ServiceOperationRisk::SensitiveRead: return "sensitive_read";
	case ServiceOperationRisk::Important: break;
	}
	return "important";
}

bool is_risk(const portus::Json& value, ServiceOperationRisk risk) {
	return value.is_string() && value.as_string() == to_text(risk);
}

std::optional<CernereUser> read_user(const portus::Json& value) {
	const portus::Json& id = value.at("id");
	const portus::Json& role = value.at("role");
	const portus::Json& display_name = value.at("displayName");
	const portus::Json* const email = value.find("email");
	if (!id.is_string() || !role.is_string() || !display_name.is_string()) return std::nullopt;
	if (!email || !(email->is_null() || email->is_string())) return std::nullopt;
	CernereUser user;
	user.id = id.as_string();
	user.display_name = display_name.as_string();
	if (email->is_string()) user.email = email->as_string();
	user.role = role.as_string();
	return user;
}

ServiceMetadata read_service_metadata(const portus::Json& value, std::int64_t now_ms) {
	const portus::Json& project_key = value.at("projectKey");
	const portus::Json& expires_at = value.at("expiresAt");
	std::optional<CernereUser> user = read_user(value.at("user"));
	if (!project_key.is_string() || !is_after(expires_at.as_string(), now_ms) || !user) {
		throw CompositeError("Invalid service authority response");
	}
	return {std::move(*user), project_key.as_string(), expires_at.as_string()};
}

bool is_after(std::string_view expires_at, std::int64_t now_ms) {
	const std::optional<std::int64_t> time = portus::parse_iso8601_ms(expires_at);
	return time && *time > now_ms;
}

bool is_capability(std::string_view text) noexcept {
	return text.size() == kCapabilityLength && std::ranges::all_of(text, &is_base64url_character);
}

std::string sha256_base64url(std::string_view bytes) {
	return portus::base64url_encode(portus::sha256(bytes));
}

}
