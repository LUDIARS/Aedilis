#include "checkin/signed_token.hpp"

#include <algorithm>
#include <cstddef>
#include <string>

#include "http/external_json.hpp"
#include "portus/crypto.hpp"
#include "portus/text.hpp"

namespace aedilis::checkin {

namespace {

constexpr char kSeparator = '.';

// Tokens arrive in bodies of at most 64 KiB. Invalid UTF-8 becomes U+FFFD, which can make the text three times
// longer than its bytes.
constexpr http::JsonLimits kPayloadLimits{.max_bytes = 3 * 65536, .max_values = 4096, .max_depth = 64};

std::string_view first_part(std::string_view token) noexcept {
	return token.substr(0, token.find(kSeparator));
}

// Empty when there is none.
std::string_view second_part(std::string_view token) noexcept {
	const std::size_t separator = token.find(kSeparator);
	if (separator == std::string_view::npos) return {};
	return first_part(token.substr(separator + 1));
}

}

std::optional<portus::Json> unverified_payload(std::string_view token) {
	const std::string_view body = first_part(token);
	if (body.empty()) return std::nullopt;
	try {
		// A byte order mark stays in the text and makes it invalid JSON, as with Node's Buffer.
		return http::parse_external_json(portus::utf8_decode_lossy(portus::base64_decode_lenient(body), false),
			kPayloadLimits);
	} catch (const portus::JsonError&) {
		return std::nullopt;
	}
}

bool is_signed_with(std::string_view token, std::string_view public_key_pem) {
	const std::string_view body = first_part(token);
	const std::string_view signature = second_part(token);
	if (body.empty() || signature.empty()) return false;
	const std::optional<std::string> key = portus::ed25519_public_from_pem(public_key_pem);
	return key && portus::ed25519_verify(*key, body, portus::base64_decode_lenient(signature));
}

bool has_two_parts(std::string_view token) noexcept {
	return std::ranges::count(token, kSeparator) == 1;
}

}
