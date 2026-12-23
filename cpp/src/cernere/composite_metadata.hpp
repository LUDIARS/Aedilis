#pragma once
// Values the Composite authority answers with, and the checks every answer goes through (auth.md §4.4).
// Port of @ludiars/cernere-composite, see composite_error.hpp.
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "portus/json.hpp"

namespace aedilis::cernere {

struct CernereUser {
	std::string id;
	std::string display_name;
	std::optional<std::string> email;
	std::string role;

	[[nodiscard]] bool operator==(const CernereUser&) const = default;
};

struct ServiceMetadata {
	CernereUser user;
	std::string project_key;
	std::string expires_at;	// ISO 8601, as received
};

enum class ServiceOperationRisk {
	Read,
	SensitiveRead,
	Important,
};

// One authenticated call to POST /api/auth/service/<action>. Blocks; throws CompositeError, portus::FetchError or
// portus::JsonError.
using AuthorityCall = std::function<portus::Json(std::string_view action, const portus::Json& body)>;

// "read", "sensitive_read" or "important".
[[nodiscard]] std::string_view to_text(ServiceOperationRisk risk) noexcept;
// True when value is the text of this risk.
[[nodiscard]] bool is_risk(const portus::Json& value, ServiceOperationRisk risk);

// The user object of an answer: id, role and displayName are strings, email is null or a string.
[[nodiscard]] std::optional<CernereUser> read_user(const portus::Json& value);

// projectKey, user and an expiresAt after now_ms. Throws CompositeError "Invalid service authority response".
[[nodiscard]] ServiceMetadata read_service_metadata(const portus::Json& value, std::int64_t now_ms);

// Whether expires_at is a readable time after now_ms.
[[nodiscard]] bool is_after(std::string_view expires_at, std::int64_t now_ms);

// /^[A-Za-z0-9_-]{43}$/: the form of permits and delegation tokens (32 bytes in base64url).
[[nodiscard]] bool is_capability(std::string_view text) noexcept;

// base64url(SHA-256(bytes)) without padding: sessionBinding, contentDigest and headersDigest.
[[nodiscard]] std::string sha256_base64url(std::string_view bytes);

}
