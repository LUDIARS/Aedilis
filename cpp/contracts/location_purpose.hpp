#pragma once
// C-4 predicate (the C++ twin of contracts/location-purpose.contract.ts).
#include <cstdint>
#include <optional>
#include <string_view>

#include "augur/contract_runtime.hpp"
#include "checkin/attestation_checkin.hpp"
#include "checkin/location_statement.hpp"
#include "checkin/signed_token.hpp"

namespace aedilis::contracts {

// A gateway's statement of its location never counts as an attendance.
inline bool location_purpose_post(const checkin::CheckinResult& result, std::string_view token) {
	const std::optional<portus::Json> payload = checkin::unverified_payload(token);
	const bool is_location = payload && payload->at("purpose").as_string() == checkin::kLocationPurpose;
	return !is_location || !result;
}

inline const auto location_purpose = augur::post_only(
	[](const checkin::CheckinResult& result, const checkin::CheckinServices&, std::string_view token,
		const checkin::CheckinSender&, std::int64_t) { return location_purpose_post(result, token); });

}
