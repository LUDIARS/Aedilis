// The cookie of a browser without a login (device-identity.ts; meetings-session.md §7.8).
#include "meetings/device_credential.hpp"

#include <string>

#include "portus/crypto.hpp"
#include "support/test.hpp"

using namespace aedilis::meetings;

AEDILIS_TEST(device_credentials_survive_the_cookie) {
	const DeviceCredential credential = new_device_credential();
	const std::optional<DeviceCredential> parsed = parse_device_credential(credential.cookie_value());
	CHECK(parsed.has_value());
	CHECK(parsed && parsed->id == credential.id);
	CHECK(parsed && parsed->secret == credential.secret);
	CHECK(new_device_credential().secret != credential.secret);
}

AEDILIS_TEST(other_cookie_values_are_no_credential) {
	const std::string id(36, 'a');
	const std::string secret(43, 'S');
	CHECK(parse_device_credential(id + "." + secret).has_value());
	for (const std::string& value : {std::string(), id + secret, id + "." + secret + "x", id + "." + secret.substr(1),
			std::string(36, 'A') + "." + secret, id + "." + std::string(43, '+'), id + "-" + secret}) {
		CHECK(!parse_device_credential(value));
	}
}

AEDILIS_TEST(secrets_are_stored_as_a_salted_hash) {
	const SecretHash hash = hash_secret("secret");
	CHECK(hash.salt.size() == 32);
	CHECK(hash.digest == portus::hex(portus::sha256(hash.salt + ":secret")));
	CHECK(matches(hash, "secret"));
	CHECK(!matches(hash, "Secret"));
	CHECK(!matches({hash.salt, "not hex"}, "secret"));
	CHECK(hash_secret("secret").salt != hash.salt);
}
