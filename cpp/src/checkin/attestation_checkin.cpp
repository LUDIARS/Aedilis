#include "checkin/attestation_checkin.hpp"

#include <cmath>
#include <optional>
#include <stdexcept>
#include <utility>

#include "checkin/attendance_store.hpp"
#include "checkin/attestation.hpp"
#include "checkin/gateway_registry.hpp"
#include "checkin/location_statement.hpp"
#include "persistence/value_codec.hpp"
#include "reservation/reservation_store.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:090aa34f */
#include "../../contracts/checkin_purpose.hpp" /* augur-inject:contract-predicate:022f2db8 */
#include "../../contracts/location_purpose.hpp" /* augur-inject:contract-predicate:2a7daa71 */

namespace aedilis::checkin {

namespace {

constexpr double kFreshnessMs = 120'000;

// Whether a registered gateway signed the token as a statement of its location.
bool is_genuine_location(persistence::SqlSession& database, std::string_view token) {
	const std::optional<LocationStatement> claimed = unverified_location_statement(token);
	if (!claimed) return false;
	const std::optional<Gateway> gateway = find_gateway(database, claimed->lan_id);
	return gateway && verified_location_statement(token, gateway->public_key_pem);
}

// PostgreSQL would refuse a fraction, and a larger number would make every later list fail in Node.
std::int64_t storable_time(double time_ms) {
	if (std::trunc(time_ms) != time_ms || std::abs(time_ms) > static_cast<double>(persistence::kMaxSafeInteger)) {
		throw std::range_error("attestation time cannot be stored");
	}
	return static_cast<std::int64_t>(time_ms);
}

// What is wrong with a genuine attestation, the first reason in Node's order.
std::optional<CheckinRefusal> refusal_of(const Attestation& attestation, const Gateway& gateway,
	const CheckinSender& sender, const CheckinPolicy& policy, std::int64_t now_ms) {
	if (attestation.facility_id != gateway.facility_id) return CheckinRefusal::GatewayFacilityMismatch;
	if (!sender.lan_id.empty() && attestation.lan_id != sender.lan_id) return CheckinRefusal::GatewayMismatch;
	if (attestation.purpose != AttestationPurpose::Attendance) return CheckinRefusal::PurposeMismatch;
	if (!sender.user_id.empty() && attestation.user_id != sender.user_id) return CheckinRefusal::SubjectMismatch;
	// Staff answer for their own decisions, whatever the site's minimum is.
	if (attestation.method != CheckinMethod::StaffOverride && attestation.assurance < policy.min_assurance) {
		return CheckinRefusal::AssuranceTooLow;
	}
	if (static_cast<double>(now_ms) - attestation.issued_at > kFreshnessMs) return CheckinRefusal::AttestationStale;
	return std::nullopt;
}

CheckinResult record(const CheckinServices& services, Attestation attestation, std::int64_t now_ms) {
	NewAttendance attendance;
	attendance.checked_in_at = storable_time(attestation.issued_at);
	attendance.user_id = std::move(attestation.user_id);
	attendance.facility_id = std::move(attestation.facility_id);
	attendance.lan_id = std::move(attestation.lan_id);
	attendance.nonce = std::move(attestation.nonce);
	attendance.method = attestation.method;
	attendance.assurance = attestation.assurance;
	attendance.reservation_id = reservation::find_confirmed_reservation_id(*services.database, attendance.user_id,
		attendance.facility_id, attendance.checked_in_at);
	std::optional<std::string> id = insert_attendance(*services.database, attendance, now_ms);
	if (!id) return std::unexpected(CheckinRefusal::ReplayDetected);
	services.notify({.user_id = attendance.user_id, .facility_id = attendance.facility_id,
		.checked_in_at = attendance.checked_in_at, .reservation_id = attendance.reservation_id});
	return CheckedIn{.attendance_id = std::move(*id), .reservation_id = std::move(attendance.reservation_id)};
}

}

CheckinResult process_checkin(const CheckinServices& services, std::string_view attestation,
	const CheckinSender& sender, std::int64_t now_ms) { return ::augur::invoke_observed(::augur::ContractSpec{"C-4", "7345e7be", "src/checkin/attestation_checkin.cpp:72"}, aedilis::contracts::location_purpose, [&]() -> CheckinResult { /* augur-inject:contract-wrap:7345e7be */ return ::augur::invoke_observed(::augur::ContractSpec{"C-2", "34bb8e09", "src/checkin/attestation_checkin.cpp:72"}, aedilis::contracts::checkin_purpose, [&]() -> CheckinResult { /* augur-inject:contract-wrap:34bb8e09 */
	const std::optional<Attestation> claimed = unverified_attestation(attestation);
	if (!claimed) {
		return std::unexpected(is_genuine_location(*services.database, attestation)
			? CheckinRefusal::PurposeMismatch : CheckinRefusal::AttestationMalformed);
	}
	const std::optional<Gateway> gateway = find_gateway(*services.database, claimed->lan_id);
	if (!gateway) return std::unexpected(CheckinRefusal::UnknownGateway);
	std::optional<Attestation> genuine = verified_attestation(attestation, gateway->public_key_pem);
	if (!genuine) return std::unexpected(CheckinRefusal::AttestationInvalid);
	if (const std::optional<CheckinRefusal> refusal = refusal_of(*genuine, *gateway, sender, services.policy, now_ms)) {
		return std::unexpected(*refusal);
	}
	return record(services, std::move(*genuine), now_ms);
}, services, attestation, sender, now_ms); /* augur-inject:contract-end:7345e7be */ }, services, attestation, sender, now_ms); /* augur-inject:contract-end:34bb8e09 */ }

}
