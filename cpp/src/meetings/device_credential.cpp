#include "meetings/device_credential.hpp"

#include <algorithm>
#include <cstddef>

#include "portus/crypto.hpp"
#include "portus/id.hpp"

namespace aedilis::meetings {

namespace {

constexpr std::size_t kIdLength = 36;
constexpr std::size_t kSecretLength = 43;
constexpr std::size_t kSecretBytes = 32;
constexpr std::size_t kSaltBytes = 16;

bool is_id_character(char c) noexcept {
	return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || c == '-';
}

bool is_secret_character(char c) noexcept {
	return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
}

std::string digest_of(std::string_view salt, std::string_view secret) {
	return portus::sha256(std::string(salt).append(":").append(secret));
}

}

std::optional<DeviceCredential> parse_device_credential(std::string_view cookie_value) {
	if (cookie_value.size() != kIdLength + 1 + kSecretLength || cookie_value[kIdLength] != '.') return std::nullopt;
	const std::string_view id = cookie_value.substr(0, kIdLength);
	const std::string_view secret = cookie_value.substr(kIdLength + 1);
	if (!std::ranges::all_of(id, &is_id_character) || !std::ranges::all_of(secret, &is_secret_character)) {
		return std::nullopt;
	}
	return DeviceCredential{std::string(id), std::string(secret)};
}

DeviceCredential new_device_credential() {
	return {portus::uuidv4(), portus::base64url_encode(portus::random_bytes(kSecretBytes))};
}

SecretHash hash_secret(std::string_view secret) {
	std::string salt = portus::hex(portus::random_bytes(kSaltBytes));
	std::string digest = portus::hex(digest_of(salt, secret));
	return {std::move(salt), std::move(digest)};
}

bool matches(const SecretHash& stored, std::string_view secret) {
	std::string expected;
	return portus::hex_decode(stored.digest, expected)
		&& portus::constant_time_equal(digest_of(stored.salt, secret), expected);
}

}
