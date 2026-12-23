#include "checkin/geo_point.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace aedilis::checkin {

namespace {

constexpr double kEarthRadiusM = 6'371'008.8;

double radians(double degrees) noexcept {
	return (degrees * std::numbers::pi) / 180;
}

double square(double value) noexcept {
	return value * value;
}

}

double distance_m(const GeoPoint& from, const GeoPoint& to) noexcept {
	const double lat_change = radians(to.lat - from.lat);
	const double lon_change = radians(to.lon - from.lon);
	const double a = square(std::sin(lat_change / 2))
		+ std::cos(radians(from.lat)) * std::cos(radians(to.lat)) * square(std::sin(lon_change / 2));
	return 2 * kEarthRadiusM * std::asin(std::min(1.0, std::sqrt(a)));
}

}
