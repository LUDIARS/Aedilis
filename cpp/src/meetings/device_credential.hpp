#pragma once
// The secret that lets a browser act as an identity without a login (device-identity.ts; meetings-session.md §7.8).
// The browser keeps "<id>.<secret>"; the database keeps only a salted hash of the secret.
#include <optional>
#include <string>
#include <string_view>

namespace aedilis::meetings {

struct DeviceCredential {
	std::string id;
	std::string secret;

	[[nodiscard]] std::string cookie_value() const { return id + "." + secret; }
};

// nullopt unless the value matches /^[0-9a-f-]{36}\.[A-Za-z0-9_-]{43}$/.
[[nodiscard]] std::optional<DeviceCredential> parse_device_credential(std::string_view cookie_value);

// A random ID and secret.
[[nodiscard]] DeviceCredential new_device_credential();

// What is stored instead of the secret, both in lower-case hex.
struct SecretHash {
	std::string salt;
	std::string digest;	// SHA-256 of salt, ":" and the secret
};

[[nodiscard]] SecretHash hash_secret(std::string_view secret);
// Compares in constant time.
[[nodiscard]] bool matches(const SecretHash& stored, std::string_view secret);

}
