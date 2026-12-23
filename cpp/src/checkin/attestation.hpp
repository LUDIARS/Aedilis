#pragma once
// A gateway's statement that it recognised a person at a facility (CONTRACTS §1, checkin.md §7.2).
#include <optional>
#include <string>
#include <string_view>

#include "checkin/attendance.hpp"

namespace aedilis::checkin {

enum class AttestationPurpose {
	Attendance,
	Mfa,	// proof of presence for a login, not an attendance
};

struct Attestation {
	std::string user_id;		// sub
	std::string facility_id;	// placeId
	std::string lan_id;			// the gateway that signed
	std::string nonce;
	double issued_at = 0;		// milliseconds by the gateway's clock; any number is possible, also infinity
	// Older gateways leave these three out.
	CheckinMethod method = CheckinMethod::Passkey;
	Assurance assurance = Assurance::Medium;
	AttestationPurpose purpose = AttestationPurpose::Attendance;
};

// The attestation in a token, without checking the signature. nullopt when it has another form.
[[nodiscard]] std::optional<Attestation> unverified_attestation(std::string_view token);

// The attestation when the key signed it. Parts of the token after the signature are ignored, as in Node.
[[nodiscard]] std::optional<Attestation> verified_attestation(std::string_view token, std::string_view public_key_pem);

}
