#pragma once
// C-2 predicate (the C++ twin of contracts/checkin-purpose.contract.ts). It looks only at the token and the result,
// so production observes it. C-3 needs the stored rows: tests/checkin/gps_checkin_test.cpp checks it.
#include <cstdint>
#include <optional>
#include <string_view>

#include "augur/contract_runtime.hpp"
#include "checkin/attestation.hpp"
#include "checkin/attestation_checkin.hpp"

namespace aedilis::contracts {

// An attestation that is meant for something else than an attendance is refused for its purpose. As in Node, one that
// an earlier check refused (an unknown gateway, a wrong signature) counts as a violation too.
inline bool checkin_purpose_post(const checkin::CheckinResult& result, std::string_view token) {
	const std::optional<checkin::Attestation> attestation = checkin::unverified_attestation(token);
	if (!attestation || attestation->purpose == checkin::AttestationPurpose::Attendance) return true;
	return !result && result.error() == checkin::CheckinRefusal::PurposeMismatch;
}

inline const auto checkin_purpose = augur::post_only(
	[](const checkin::CheckinResult& result, const checkin::CheckinServices&, std::string_view token,
		const checkin::CheckinSender&, std::int64_t) { return checkin_purpose_post(result, token); });

}
