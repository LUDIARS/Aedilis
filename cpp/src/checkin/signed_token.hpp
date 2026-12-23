#pragma once
// The tokens a gateway (Ostiarius) signs with its Ed25519 key: base64url(JSON) "." base64url(signature). The
// signature covers the text of the first part, not the JSON (CONTRACTS §1, checkin.md §7.1–§7.3).
#include <optional>
#include <string_view>

#include "portus/json.hpp"

namespace aedilis::checkin {

// The JSON of the first part whether or not anyone signed it. Use it only to find the gateway whose key decides.
// nullopt when it is not JSON. base64url is read as leniently as Node does.
[[nodiscard]] std::optional<portus::Json> unverified_payload(std::string_view token);

// Whether the second part is the signature of the first. Parts after the second are not looked at. False for a key
// that cannot be read or is not Ed25519.
[[nodiscard]] bool is_signed_with(std::string_view token, std::string_view public_key_pem);

// Whether the token has exactly two parts. Either may be empty.
[[nodiscard]] bool has_two_parts(std::string_view token) noexcept;

}
