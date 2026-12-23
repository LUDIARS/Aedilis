// Recording an attendance from an attestation (test/checkin.test.ts, checkin.md §9.1), with the contracts C-2 and C-4.
#include "checkin/attestation_checkin.hpp"

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

#include "../../contracts/checkin_purpose.hpp"
#include "../../contracts/location_purpose.hpp"
#include "support/checkin_fixture.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::checkin;
using aedilis::testing::attestation_claims;
using aedilis::testing::CheckinFixture;
using aedilis::testing::GatewaySigner;
using portus::Json;

constexpr std::int64_t kNow = 1'791'162'000'000;

const CheckinSender kAlice{.user_id = "user-alice", .lan_id = {}};
const CheckinSender kGateway{.user_id = {}, .lan_id = "lan-1"};

Json claims_with(std::string name, Json value) {
	Json claims = attestation_claims(kNow);
	claims.set(std::move(name), std::move(value));
	return claims;
}

// The check-in with both contracts checked.
CheckinResult check_in_with(const CheckinFixture& fixture, const std::string& token, const CheckinSender& sender) {
	CheckinResult result = process_checkin(fixture.services, token, sender, kNow);
	CHECK(aedilis::contracts::checkin_purpose_post(result, token));
	CHECK(aedilis::contracts::location_purpose_post(result, token));
	return result;
}

CheckinResult check_in(const CheckinFixture& fixture, const Json& claims, const CheckinSender& sender = kAlice) {
	return check_in_with(fixture, fixture.gateway.sign(claims), sender);
}

bool is_refused(const CheckinFixture& fixture, const CheckinResult& result, CheckinRefusal refusal) {
	return !result && result.error() == refusal && fixture.tables->rows.attendance.empty() && fixture.events.empty();
}

}

AEDILIS_TEST(checkin_without_a_reservation_is_recorded) {
	const CheckinFixture fixture;
	const CheckinResult result = check_in(fixture, attestation_claims(kNow));
	CHECK(result.has_value());
	CHECK(fixture.tables->rows.attendance.size() == 1);
	if (!result || fixture.tables->rows.attendance.empty()) return;
	CHECK(!result->reservation_id);
	const aedilis::testing::StoredAttendance& stored = fixture.tables->rows.attendance.front();
	CHECK(stored.id == result->attendance_id);
	CHECK(stored.created_at == kNow);
	CHECK(stored.record.user_id == "user-alice");
	CHECK(stored.record.facility_id == "room-101");
	CHECK(stored.record.lan_id == "lan-1");
	CHECK(stored.record.checked_in_at == kNow);
	CHECK(stored.record.nonce == "nonce-1");
	CHECK(stored.record.method == CheckinMethod::Passkey);
	CHECK(stored.record.assurance == Assurance::Medium);
	CHECK(fixture.events.size() == 1);
	CHECK(fixture.events.front() == (AttendanceEvent{"user-alice", "room-101", kNow, std::nullopt}));
}

AEDILIS_TEST(checkin_matches_a_reservation_that_covers_the_time) {
	CheckinFixture fixture;
	fixture.reserve("booking", {kNow - 60'000, kNow + 60'000});
	const CheckinResult result = check_in(fixture, attestation_claims(kNow));
	CHECK(result && result->reservation_id == "booking");
	CHECK(fixture.events.front().reservation_id == "booking");
}

AEDILIS_TEST(checkin_does_not_match_a_cancelled_reservation) {
	CheckinFixture fixture;
	fixture.reserve("booking", {kNow - 60'000, kNow + 60'000});
	fixture.tables->rows.reservations.front().state = aedilis::reservation::kCancelled;
	const CheckinResult result = check_in(fixture, attestation_claims(kNow));
	CHECK(result && !result->reservation_id);
}

AEDILIS_TEST(checkin_of_somebody_else_is_refused) {
	const CheckinFixture fixture;
	CHECK(is_refused(fixture, check_in(fixture, claims_with("sub", "someone-else")), CheckinRefusal::SubjectMismatch));
}

AEDILIS_TEST(checkin_is_accepted_for_120_seconds) {
	const CheckinFixture fixture;
	CHECK(is_refused(fixture, check_in(fixture, attestation_claims(kNow - 120'001)), CheckinRefusal::AttestationStale));
	CHECK(check_in(fixture, attestation_claims(kNow - 120'000)).has_value());
	// The gateway's clock may be ahead, by any time.
	CHECK(check_in(fixture, attestation_claims(kNow + 86'400'000, "nonce-2")).has_value());
}

AEDILIS_TEST(checkin_attestation_counts_once) {
	const CheckinFixture fixture;
	const std::string token = fixture.gateway.sign(attestation_claims(kNow));
	CHECK(check_in_with(fixture, token, kAlice).has_value());
	const CheckinResult again = check_in_with(fixture, token, kAlice);
	CHECK(!again && again.error() == CheckinRefusal::ReplayDetected);
	CHECK(fixture.tables->rows.attendance.size() == 1);
	CHECK(fixture.events.size() == 1);
}

AEDILIS_TEST(checkin_needs_a_registered_gateway_and_its_signature) {
	const CheckinFixture fixture;
	CHECK(is_refused(fixture, check_in(fixture, claims_with("lanId", "ghost-lan")), CheckinRefusal::UnknownGateway));
	CHECK(is_refused(fixture, check_in_with(fixture, GatewaySigner().sign(attestation_claims(kNow)), kAlice),
		CheckinRefusal::AttestationInvalid));
	CHECK(is_refused(fixture, check_in_with(fixture, "not-a-valid-token", kAlice),
		CheckinRefusal::AttestationMalformed));
}

AEDILIS_TEST(checkin_by_the_gateway_itself) {
	const CheckinFixture fixture;
	CHECK(is_refused(fixture, check_in(fixture, attestation_claims(kNow), {.user_id = {}, .lan_id = "other-lan"}),
		CheckinRefusal::GatewayMismatch));
	CHECK(is_refused(fixture, check_in(fixture, claims_with("placeId", "room-202"), kGateway),
		CheckinRefusal::GatewayFacilityMismatch));
	Json claims = claims_with("method", "face");
	claims.set("assurance", "high");
	CHECK(check_in(fixture, claims, kGateway).has_value());
	CHECK(fixture.tables->rows.attendance.front().record.method == CheckinMethod::Face);
	CHECK(fixture.tables->rows.attendance.front().record.assurance == Assurance::High);
}

AEDILIS_TEST(checkin_accepts_only_attendance_attestations) {
	const CheckinFixture fixture;
	for (const CheckinSender& sender : {kAlice, kGateway}) {
		CHECK(is_refused(fixture, check_in(fixture, claims_with("purpose", "mfa"), sender),
			CheckinRefusal::PurposeMismatch));
	}
	CHECK(check_in(fixture, claims_with("purpose", "attendance")).has_value());
}

AEDILIS_TEST(checkin_needs_the_assurance_of_the_site) {
	CheckinFixture fixture;
	Json claims = claims_with("method", "session");
	claims.set("assurance", "low");
	CHECK(is_refused(fixture, check_in(fixture, claims), CheckinRefusal::AssuranceTooLow));
	// Staff decide for themselves.
	claims.set("method", "staff_override");
	claims.set("nonce", "by staff");
	CHECK(check_in(fixture, claims).has_value());
	fixture.services.policy.min_assurance = Assurance::Low;
	claims.set("method", "session");
	claims.set("nonce", "by session");
	CHECK(check_in(fixture, claims).has_value());
}

// C-4: a genuine location statement is refused for its purpose, any other one for its form.
AEDILIS_TEST(checkin_refuses_a_location_statement) {
	const CheckinFixture fixture;
	const Json statement = Json::object({{"lanId", "lan-1"}, {"facilityId", "room-101"}, {"lat", 35}, {"lon", 139},
		{"radiusM", 50}, {"issuedAt", kNow}, {"purpose", "location"}});
	CHECK(is_refused(fixture, check_in(fixture, statement), CheckinRefusal::PurposeMismatch));
	CHECK(is_refused(fixture, check_in_with(fixture, GatewaySigner().sign(statement), kAlice),
		CheckinRefusal::AttestationMalformed));
}

AEDILIS_TEST(checkin_at_a_time_that_cannot_be_stored_records_nothing) {
	const CheckinFixture fixture;
	const std::string fraction = fixture.gateway.sign(claims_with("issuedAt", static_cast<double>(kNow) + 0.5));
	const std::string endless = fixture.gateway.sign_text(
		R"({"sub":"user-alice","placeId":"room-101","lanId":"lan-1","nonce":"n","issuedAt":1e400})");
	for (const std::string& token : {fraction, endless}) {
		CHECK_THROWS_MESSAGE(process_checkin(fixture.services, token, kAlice, kNow), std::range_error,
			"attestation time cannot be stored");
	}
	CHECK(fixture.tables->rows.attendance.empty());
	CHECK(fixture.events.empty());
}

AEDILIS_TEST(purpose_contracts_notice_an_accepted_token) {
	const GatewaySigner gateway;
	const CheckinResult accepted = CheckedIn{"id", std::nullopt};
	const CheckinResult refused = std::unexpected(CheckinRefusal::PurposeMismatch);
	const std::string mfa = gateway.sign(claims_with("purpose", "mfa"));
	CHECK(!aedilis::contracts::checkin_purpose_post(accepted, mfa));
	CHECK(aedilis::contracts::checkin_purpose_post(refused, mfa));
	CHECK(aedilis::contracts::checkin_purpose_post(accepted, gateway.sign(attestation_claims(kNow))));
	const std::string location = gateway.sign(Json::object({{"purpose", "location"}}));
	CHECK(!aedilis::contracts::location_purpose_post(accepted, location));
	CHECK(aedilis::contracts::location_purpose_post(refused, location));
}
