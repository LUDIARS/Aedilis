#include "checkin/location_statement.hpp"

#include <cmath>

#include "checkin/signed_token.hpp"

namespace aedilis::checkin {

namespace {

bool is_finite(const portus::Json& value) {
	return value.is_number() && std::isfinite(value.as_number());
}

bool is_within(const portus::Json& value, double limit) {
	return is_finite(value) && std::abs(value.as_number()) <= limit;
}

}

std::optional<LocationStatement> unverified_location_statement(std::string_view token) {
	const std::optional<portus::Json> payload = unverified_payload(token);
	if (!payload) return std::nullopt;
	const portus::Json& lan_id = payload->at("lanId");
	const portus::Json& facility_id = payload->at("facilityId");
	const portus::Json& lat = payload->at("lat");
	const portus::Json& lon = payload->at("lon");
	const portus::Json& radius_m = payload->at("radiusM");
	const portus::Json& issued_at = payload->at("issuedAt");
	const portus::Json& purpose = payload->at("purpose");
	if (lan_id.as_string().empty() || !facility_id.is_string() || !is_within(lat, kMaxLatitude)
		|| !is_within(lon, kMaxLongitude) || !is_finite(radius_m) || radius_m.as_number() < 0 || !is_finite(issued_at)
		|| !purpose.is_string()) {
		return std::nullopt;
	}
	return LocationStatement{
		.lan_id = lan_id.as_string(),
		.facility_id = facility_id.as_string(),
		.place = {.lat = lat.as_number(), .lon = lon.as_number()},
		.radius_m = radius_m.as_number(),
		.issued_at = issued_at.as_number(),
		.purpose = purpose.as_string(),
	};
}

std::optional<LocationStatement> verified_location_statement(std::string_view token,
	std::string_view public_key_pem) {
	if (!has_two_parts(token) || !is_signed_with(token, public_key_pem)) return std::nullopt;
	std::optional<LocationStatement> statement = unverified_location_statement(token);
	if (statement && statement->purpose != kLocationPurpose) return std::nullopt;
	return statement;
}

}
