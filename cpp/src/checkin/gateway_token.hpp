#pragma once
// The bearer token a gateway sends when it calls the service itself (gateway-token.ts, checkin.md §7.11).
#include <optional>
#include <string>
#include <string_view>

namespace aedilis::checkin {

// 256 random bits as base64url. Shown once, to the administrator who registers the gateway; only its hash is stored.
[[nodiscard]] std::string issue_gateway_token();

// SHA-256 as lower-case hex.
[[nodiscard]] std::string hash_gateway_token(std::string_view token);

// The token of "Bearer <token>", exactly in this form, with at least 32 base64url characters. Borrows the header.
[[nodiscard]] std::optional<std::string_view> gateway_token_from(std::string_view authorization) noexcept;

}
