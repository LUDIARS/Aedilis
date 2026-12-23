#pragma once
// Recording an attendance from a gateway's attestation (processCheckin, CONTRACTS §4, checkin.md §7.4).
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>

#include "checkin/attendance.hpp"
#include "checkin/checkin_services.hpp"

namespace aedilis::checkin {

enum class CheckinRefusal {
	AttestationMalformed,
	UnknownGateway,
	AttestationInvalid,
	GatewayFacilityMismatch,	// the gateway vouched for a facility that is not its own
	GatewayMismatch,			// the sender is another gateway than the one that signed
	PurposeMismatch,			// signed for something else than an attendance
	SubjectMismatch,			// the sender is another person
	AssuranceTooLow,
	AttestationStale,
	ReplayDetected,
};

using CheckinResult = std::expected<CheckedIn, CheckinRefusal>;

// Who hands in the attestation. "" does not limit the attestation.
struct CheckinSender {
	std::string user_id;	// a logged-in person may check in only themselves
	std::string lan_id;		// a gateway may hand in only what it signed itself
};

// An attestation is accepted for 120 s after it was issued. One from the future is accepted too, as in Node.
// Throws persistence::DatabaseError, and std::range_error for an accepted attestation whose time is not a whole
// number of milliseconds that JavaScript holds exactly; nothing is stored then.
[[nodiscard]] CheckinResult process_checkin(const CheckinServices& services, std::string_view attestation,
	const CheckinSender& sender, std::int64_t now_ms);

}
