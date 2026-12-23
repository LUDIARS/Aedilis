// Distances on the earth (checkin.md §7.8).
#include "checkin/geo_point.hpp"

#include <cmath>
#include <numbers>

#include "support/photo_builder.hpp"
#include "support/test.hpp"

namespace {

using aedilis::checkin::distance_m;
using aedilis::checkin::GeoPoint;

constexpr double kEarthRadiusM = 6'371'008.8;

bool is_near(double actual, double expected) {
	return std::abs(actual - expected) < 0.001;
}

}

AEDILIS_TEST(distance_between_places) {
	const GeoPoint station{35.681236, 139.767125};
	CHECK(distance_m(station, station) == 0);
	const GeoPoint further_north{aedilis::testing::latitude_north_of(station.lat, 20), station.lon};
	CHECK(is_near(distance_m(station, further_north), 20));
	CHECK(distance_m(station, further_north) == distance_m(further_north, station));
	CHECK(is_near(distance_m({0, 0}, {0, 1}), kEarthRadiusM * std::numbers::pi / 180));
}

AEDILIS_TEST(distance_across_the_date_line_and_to_the_other_side) {
	CHECK(is_near(distance_m({0, 179.5}, {0, -179.5}), kEarthRadiusM * std::numbers::pi / 180));
	CHECK(is_near(distance_m({90, 0}, {-90, 0}), kEarthRadiusM * std::numbers::pi));
}
