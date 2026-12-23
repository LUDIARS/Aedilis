// The form of an attestation (checkin.md §7.2).
#include "checkin/attestation.hpp"

#include <cmath>
#include <optional>
#include <string>
#include <utility>

#include "support/checkin_fixture.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::checkin;
using portus::Json;

std::optional<Attestation> read(const Json& claims) {
	static const aedilis::testing::GatewaySigner kGateway;
	return unverified_attestation(kGateway.sign(claims));
}

// The default claims with one of them replaced.
std::optional<Attestation> read_with(std::string name, Json value) {
	Json claims = aedilis::testing::attestation_claims(1000);
	claims.set(std::move(name), std::move(value));
	return read(claims);
}

}

AEDILIS_TEST(attestation_of_an_older_gateway_gets_the_defaults) {
	const std::optional<Attestation> attestation = read(aedilis::testing::attestation_claims(1000, "n"));
	CHECK(attestation.has_value());
	if (!attestation) return;
	CHECK(attestation->user_id == "user-alice");
	CHECK(attestation->facility_id == "room-101");
	CHECK(attestation->lan_id == "lan-1");
	CHECK(attestation->nonce == "n");
	CHECK(attestation->issued_at == 1000);
	CHECK(attestation->method == CheckinMethod::Passkey);
	CHECK(attestation->assurance == Assurance::Medium);
	CHECK(attestation->purpose == AttestationPurpose::Attendance);
}

AEDILIS_TEST(attestation_words_are_read) {
	CHECK(read_with("method", "face_passive")->method == CheckinMethod::FacePassive);
	CHECK(read_with("method", "staff_override")->method == CheckinMethod::StaffOverride);
	CHECK(read_with("assurance", "manual")->assurance == Assurance::Manual);
	CHECK(read_with("purpose", "attendance")->purpose == AttestationPurpose::Attendance);
	CHECK(read_with("purpose", "mfa")->purpose == AttestationPurpose::Mfa);
}

AEDILIS_TEST(attestation_with_an_unknown_word_is_refused) {
	for (const char* const name : {"method", "assurance", "purpose"}) {
		CHECK(!read_with(name, "other"));
		CHECK(!read_with(name, ""));
		CHECK(!read_with(name, Json()));
		CHECK(!read_with(name, 1));
	}
	// Only the service itself records a GPS check-in.
	CHECK(!read_with("method", "gps"));
	CHECK(!read_with("purpose", "location"));
}

AEDILIS_TEST(attestation_needs_every_claim_with_its_type) {
	for (const char* const name : {"sub", "placeId", "lanId", "nonce"}) {
		CHECK(!read_with(name, Json()));
		CHECK(!read_with(name, 1));
		CHECK(read_with(name, "").has_value());
	}
	CHECK(!read_with("issuedAt", "1000"));
	CHECK(read_with("issuedAt", -0.5)->issued_at == -0.5);
	CHECK(!read(Json::array()));
	CHECK(!read("text"));
	CHECK(!unverified_attestation("not-a-valid-token"));
}

// JSON.parse('1e400') is Infinity, which is a number.
AEDILIS_TEST(attestation_time_may_be_infinite) {
	const aedilis::testing::GatewaySigner gateway;
	const std::optional<Attestation> attestation = unverified_attestation(gateway.sign_text(
		R"({"sub":"a","placeId":"b","lanId":"c","nonce":"d","issuedAt":1e400})"));
	CHECK(attestation && std::isinf(attestation->issued_at));
}

AEDILIS_TEST(attestation_is_verified_with_the_key) {
	const aedilis::testing::GatewaySigner gateway;
	const std::string token = gateway.sign(aedilis::testing::attestation_claims(1000));
	CHECK(verified_attestation(token, gateway.public_key_pem()).has_value());
	CHECK(verified_attestation(token + ".more", gateway.public_key_pem()).has_value());
	CHECK(!verified_attestation(token, aedilis::testing::GatewaySigner().public_key_pem()));
}
