#pragma once
// A gateway's statement of where its facility is, for people who check in by GPS (CONTRACTS §6 G1, checkin.md §7.3).
#include <optional>
#include <string>
#include <string_view>

#include "checkin/geo_point.hpp"

namespace aedilis::checkin {

inline constexpr std::string_view kLocationPurpose = "location";

struct LocationStatement {
	std::string lan_id;	// the gateway that signed, never empty
	std::string facility_id;
	GeoPoint place;
	double radius_m = 0;	// not negative
	double issued_at = 0;	// milliseconds by the gateway's clock, finite
	std::string purpose;	// kLocationPurpose once verified
};

// The statement in a token, without checking the signature or the purpose. nullopt when it has another form.
[[nodiscard]] std::optional<LocationStatement> unverified_location_statement(std::string_view token);

// The statement when the key signed it, it is meant as a location and the token has no third part.
[[nodiscard]] std::optional<LocationStatement> verified_location_statement(std::string_view token,
	std::string_view public_key_pem);

}
