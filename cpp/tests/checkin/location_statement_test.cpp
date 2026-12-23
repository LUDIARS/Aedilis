// The form of a location statement (checkin.md §7.3).
#include "checkin/location_statement.hpp"

#include <optional>
#include <string>
#include <utility>

#include "portus/json.hpp"
#include "support/gateway_signer.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::checkin;
using aedilis::testing::GatewaySigner;
using portus::Json;

const GatewaySigner& gateway() {
	static const GatewaySigner kGateway;
	return kGateway;
}

Json location_claims() {
	return Json::object({{"lanId", "lan-1"}, {"facilityId", "room-101"}, {"lat", 35.5}, {"lon", 139.5}, {"radiusM", 50},
		{"issuedAt", 1000}, {"purpose", "location"}});
}

std::string token_with(std::string name, Json value) {
	Json claims = location_claims();
	claims.set(std::move(name), std::move(value));
	return gateway().sign(claims);
}

}

AEDILIS_TEST(location_statement_is_read_and_verified) {
	const std::string token = gateway().sign(location_claims());
	const std::optional<LocationStatement> statement = verified_location_statement(token, gateway().public_key_pem());
	CHECK(statement.has_value());
	if (!statement) return;
	CHECK(statement->lan_id == "lan-1");
	CHECK(statement->facility_id == "room-101");
	CHECK(statement->place == (GeoPoint{35.5, 139.5}));
	CHECK(statement->radius_m == 50);
	CHECK(statement->issued_at == 1000);
	CHECK(!verified_location_statement(token, GatewaySigner().public_key_pem()));
	// Unlike an attestation, it may not have a third part.
	CHECK(!verified_location_statement(token + ".more", gateway().public_key_pem()));
	CHECK(unverified_location_statement(token + ".more").has_value());
}

AEDILIS_TEST(location_statement_for_another_purpose_does_not_verify) {
	const std::string token = token_with("purpose", "attendance");
	CHECK(unverified_location_statement(token).has_value());
	CHECK(!verified_location_statement(token, gateway().public_key_pem()));
}

AEDILIS_TEST(location_statement_needs_possible_values) {
	for (const char* const name : {"lanId", "facilityId", "lat", "lon", "radiusM", "issuedAt", "purpose"}) {
		CHECK(!unverified_location_statement(token_with(name, Json())));
		CHECK(!unverified_location_statement(token_with(name, Json::array())));
	}
	CHECK(!unverified_location_statement(token_with("lanId", "")));
	CHECK(unverified_location_statement(token_with("facilityId", "")).has_value());
	CHECK(unverified_location_statement(token_with("lat", -90)).has_value());
	CHECK(!unverified_location_statement(token_with("lat", 90.1)));
	CHECK(unverified_location_statement(token_with("lon", 180)).has_value());
	CHECK(!unverified_location_statement(token_with("lon", -180.1)));
	CHECK(unverified_location_statement(token_with("radiusM", 0)).has_value());
	CHECK(!unverified_location_statement(token_with("radiusM", -1)));
	CHECK(!unverified_location_statement("garbage"));
}
