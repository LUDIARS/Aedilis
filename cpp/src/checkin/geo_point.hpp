#pragma once
// Places on the earth and the distance between them (server/checkin/geo.ts, checkin.md §7.8).

namespace aedilis::checkin {

// The largest magnitudes in degrees.
inline constexpr double kMaxLatitude = 90;
inline constexpr double kMaxLongitude = 180;

// Decimal degrees, negative for south and west.
struct GeoPoint {
	double lat = 0;
	double lon = 0;

	[[nodiscard]] bool operator==(const GeoPoint&) const = default;
};

// Great-circle distance in metres (haversine). The operations are in Node's order, so both round alike; sin, cos
// and asin may still differ from V8's in the last bit.
[[nodiscard]] double distance_m(const GeoPoint& from, const GeoPoint& to) noexcept;

}
