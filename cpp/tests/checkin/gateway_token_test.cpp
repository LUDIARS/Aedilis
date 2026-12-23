// The bearer tokens of gateways (checkin.md §7.11).
#include "checkin/gateway_token.hpp"

#include <string>

#include "support/test.hpp"

using namespace aedilis::checkin;

AEDILIS_TEST(gateway_token_is_random_and_accepted) {
	const std::string token = issue_gateway_token();
	CHECK(token.size() == 43);
	CHECK(token != issue_gateway_token());
	const std::string header = "Bearer " + token;
	CHECK(gateway_token_from(header) == token);
}

AEDILIS_TEST(gateway_token_hash_is_sha_256_in_hex) {
	CHECK(hash_gateway_token("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

AEDILIS_TEST(gateway_token_needs_the_exact_header_form) {
	const std::string token(32, 'a');
	CHECK(gateway_token_from("Bearer " + token).has_value());
	const std::string accepted_characters = "Bearer AZaz09-_" + token;
	CHECK(gateway_token_from(accepted_characters).has_value());
	for (const std::string& header : {std::string(), token, "bearer " + token, "Bearer  " + token, "Bearer " + token + " ",
			"Bearer " + token + "=", "Bearer " + token.substr(1), "Basic " + token}) {
		CHECK(!gateway_token_from(header));
	}
}
