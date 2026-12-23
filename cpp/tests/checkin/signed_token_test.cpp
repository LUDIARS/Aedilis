// The tokens a gateway signs (checkin.md §7.1, §9.7).
#include "checkin/signed_token.hpp"

#include <string>

#include "portus/crypto.hpp"
#include "support/gateway_signer.hpp"
#include "support/test.hpp"

namespace {

using aedilis::checkin::has_two_parts;
using aedilis::checkin::is_signed_with;
using aedilis::checkin::unverified_payload;
using aedilis::testing::GatewaySigner;
using portus::Json;

}

AEDILIS_TEST(signed_token_verifies_only_with_its_key) {
	const GatewaySigner gateway;
	const GatewaySigner other;
	const std::string token = gateway.sign(Json::object({{"a", 1}}));
	CHECK(is_signed_with(token, gateway.public_key_pem()));
	CHECK(!is_signed_with(token, other.public_key_pem()));
	CHECK(!is_signed_with(token, aedilis::testing::new_rsa_public_pem()));
	CHECK(!is_signed_with(token, "PEM2"));
	CHECK(!is_signed_with("x" + token, gateway.public_key_pem()));
	CHECK(!is_signed_with(token.substr(0, token.find('.')), gateway.public_key_pem()));
	CHECK(!is_signed_with(token.substr(0, token.find('.') + 1), gateway.public_key_pem()));
	CHECK(!is_signed_with("", gateway.public_key_pem()));
}

AEDILIS_TEST(signed_token_ignores_a_third_part) {
	const GatewaySigner gateway;
	const std::string token = gateway.sign(Json::object({{"a", 1}}));
	CHECK(is_signed_with(token + ".more", gateway.public_key_pem()));
	CHECK(unverified_payload(token + ".more") == Json::object({{"a", 1}}));
	CHECK(has_two_parts(token));
	CHECK(!has_two_parts(token + ".more"));
	CHECK(!has_two_parts("alone"));
	CHECK(has_two_parts("."));
}

AEDILIS_TEST(token_payload_is_read_without_the_signature) {
	const std::string body = portus::base64url_encode(R"({"name":"制作"})");
	CHECK(unverified_payload(body) == Json::object({{"name", "制作"}}));
	CHECK(unverified_payload(body + ".nonsense") == Json::object({{"name", "制作"}}));
	CHECK(!unverified_payload(""));
	CHECK(!unverified_payload(".abc"));
	CHECK(!unverified_payload("not-a-valid-token"));
	CHECK(!unverified_payload(portus::base64url_encode("\xEF\xBB\xBF{}")));
}

// Buffer.from(text, 'base64'): other characters are skipped, '=' ends the data, both alphabets are accepted.
AEDILIS_TEST(token_base64_is_read_leniently) {
	CHECK(unverified_payload("ey Jh\nIjox!fQ") == Json::object({{"a", 1}}));
	CHECK(unverified_payload("eyJhIjoxfQ==eyJh") == Json::object({{"a", 1}}));
	CHECK(unverified_payload("IuODuz8i=") == Json("・?"));
	CHECK(unverified_payload("Ij8/PyI") == Json("???"));
	CHECK(unverified_payload("Ij8_PyI") == Json("???"));
}
