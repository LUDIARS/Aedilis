#pragma once
// The digest of the request headers a delegation covers (delegationHeadersDigest, auth.md §7.8). GLab computes the
// same digest over the request it sends, so the result must match Node's byte for byte.
// Port of @ludiars/cernere-composite delegation.ts, see composite_error.hpp.
#include <span>
#include <string>
#include <string_view>

#include "portus/http_message.hpp"

namespace aedilis::cernere {

// base64url(SHA-256(JSON.stringify([[name, value or null], …]))) over the standard semantic headers and additional
// (lower-case names chosen by the route), sorted and without duplicates. Header bytes count as Latin-1.
// Throws CompositeError for more than 32 additional names or one that carries a credential.
[[nodiscard]] std::string delegation_headers_digest(const portus::Headers& headers,
	std::span<const std::string_view> additional);

}
