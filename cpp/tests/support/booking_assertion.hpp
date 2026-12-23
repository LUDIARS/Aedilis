#pragma once
// Signs x-glab-booking-context assertions as GLab does (auth.md §7.3, §9.2).
#include <cstdint>
#include <string>
#include <string_view>

#include "portus/crypto.hpp"
#include "portus/json.hpp"

namespace aedilis::testing {

inline constexpr std::string_view kContextSecret = "test-key-with-at-least-thirty-two-bytes";

// The default statement: "member" belongs to team "project-a" and may send POST /api/reservations with body "{}"
// until 31000 ms.
[[nodiscard]] inline portus::Json booking_statement() {
	using portus::Json;
	return Json::object({
		{"version", 1},
		{"source", "glab"},
		{"userId", "member"},
		{"groups", Json::array({Json::object({{"kind", "team"}, {"id", "project-a"}, {"name", "制作A"}})})},
		{"method", "POST"},
		{"path", "/api/reservations"},
		{"bodyHash", portus::hex(portus::sha256("{}"))},
		{"expiresAt", 31000},
	});
}

[[nodiscard]] inline std::string sign_booking_statement(const portus::Json& statement,
	std::string_view secret = kContextSecret) {
	const std::string payload = portus::base64url_encode(statement.dump());
	return payload + "." + portus::base64url_encode(portus::hmac_sha256(secret, payload));
}

}
