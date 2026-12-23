#include "booking_access/booking_context.hpp"

#include <optional>
#include <string>

#include "http/external_json.hpp"
#include "portus/crypto.hpp"
#include "portus/json.hpp"
#include "portus/text.hpp"

namespace aedilis::booking_access {

namespace {

constexpr std::size_t kMaxAssertionBytes = 32768;
constexpr std::size_t kMaxGroups = 200;
constexpr std::size_t kMaxGroupIdLength = 200;		// UTF-16 units, as JavaScript counts
constexpr std::size_t kMaxGroupNameLength = 300;	// UTF-16 units
constexpr double kMaxLifetimeMs = 30000;
// Invalid UTF-8 becomes U+FFFD, so the decoded payload can be longer than its bytes.
constexpr http::JsonLimits kPayloadLimits{.max_bytes = 3 * kMaxAssertionBytes, .max_values = 8192, .max_depth = 16};

void require(bool condition) {
	if (!condition) throw InvalidBookingContext();
}

// The payload part of an assertion whose signature matches.
std::string signed_payload(std::string_view assertion, std::string_view secret) {
	require(secret.size() >= kMinContextSecretBytes && assertion.size() <= kMaxAssertionBytes);
	const std::size_t dot = assertion.find('.');
	require(dot != std::string_view::npos && assertion.find('.', dot + 1) == std::string_view::npos);
	const std::string_view payload = assertion.substr(0, dot);
	const std::string_view signature = assertion.substr(dot + 1);
	require(!payload.empty() && !signature.empty());
	std::string supplied;
	require(portus::base64url_decode_strict(signature, supplied));
	require(portus::constant_time_equal(supplied, portus::hmac_sha256(secret, payload)));
	std::string decoded;
	require(portus::base64url_decode_strict(payload, decoded));
	return portus::utf8_decode_lossy(decoded, false);
}

bool is_text(const portus::Json& value, std::string_view expected) {
	return value.is_string() && value.as_string() == expected;
}

bool is_text_up_to(const portus::Json& value, std::size_t max_length) {
	return value.is_string() && !value.as_string().empty() && portus::utf16_length(value.as_string()) <= max_length;
}

void require_binding(const portus::Json& value, const SignedRequest& request, std::int64_t now_ms) {
	require(value.at("version").is_number() && value.at("version").as_number() == 1);
	require(is_text(value.at("source"), "glab") && is_text(value.at("userId"), request.user_id));
	require(is_text(value.at("method"), request.method) && is_text(value.at("path"), request.target));
	require(is_text(value.at("bodyHash"), portus::hex(portus::sha256(request.body))));
	const portus::Json& expires_at = value.at("expiresAt");
	const auto now = static_cast<double>(now_ms);
	require(expires_at.is_number() && expires_at.as_number() > now && expires_at.as_number() <= now + kMaxLifetimeMs);
}

BookingGroup read_group(const portus::Json& item) {
	const portus::Json& kind_text = item.at("kind");
	const std::optional<GroupKind> kind = kind_text.is_string() ? group_kind_from(kind_text.as_string()) : std::nullopt;
	require(kind && is_text_up_to(item.at("id"), kMaxGroupIdLength) && is_text_up_to(item.at("name"), kMaxGroupNameLength));
	// Present but not exactly true, or claimed for a team, spoils the whole assertion.
	const portus::Json* const representative = item.find("representative");
	require(!representative || (representative->as_bool() && *kind == GroupKind::Organization));
	return {*kind, item.at("id").as_string(), item.at("name").as_string(), representative != nullptr};
}

std::vector<BookingGroup> read_groups(const portus::Json& items) {
	require(items.is_array() && items.items().size() <= kMaxGroups);
	std::vector<BookingGroup> groups;
	groups.reserve(items.items().size());
	for (const portus::Json& item : items.items()) groups.push_back(read_group(item));
	return groups;
}

portus::Json parse_payload(std::string_view text) {
	try {
		return http::parse_external_json(text, kPayloadLimits);
	} catch (const portus::JsonError&) {
		throw InvalidBookingContext();
	}
}

}

std::vector<BookingGroup> verify_booking_context(std::string_view assertion, std::string_view secret,
	const SignedRequest& request, std::int64_t now_ms) {
	require(!request.user_id.empty());
	const portus::Json value = parse_payload(signed_payload(assertion, secret));
	require_binding(value, request, now_ms);
	return read_groups(value.at("groups"));
}

}
