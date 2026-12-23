// parseMinute (reservation.md §7 P1).
#include "reservation/minute_time.hpp"

#include "support/test.hpp"

namespace {

using aedilis::reservation::parse_minute;

constexpr std::int64_t kTen = 1'830'333'600'000;	// 2028-01-01T10:00:00Z
constexpr std::int64_t kNineHours = 9 * 3'600'000;

std::optional<std::int64_t> in_japan(std::int64_t wall_ms) {
	return wall_ms - kNineHours;
}

std::optional<std::int64_t> parse(const portus::Json& value) {
	return parse_minute(value, &in_japan);
}

}

AEDILIS_TEST(minute_time_cuts_off_seconds) {
	for (const char* const text : {"2028-01-01T10:00:00Z", "2028-01-01T10:00:59.999Z", "2028-01-01T19:00+09:00"}) {
		CHECK(parse(text) == kTen);
	}
	// Towards the past, also before 1970.
	CHECK(parse("1969-12-31T23:59:59Z") == -60'000);
}

AEDILIS_TEST(minute_time_without_an_offset_is_local) {
	CHECK(parse("2028-01-01T19:00") == kTen);
	CHECK(parse("2028-01-01T19:00:30.5") == kTen);
	// A date alone is UTC.
	CHECK(parse("2028-01-01") == kTen - 10 * 3'600'000);
}

AEDILIS_TEST(minute_time_refuses_everything_else) {
	for (const portus::Json& value : {portus::Json(), portus::Json(1830333600000.0), portus::Json(true),
			portus::Json::object(), portus::Json(""), portus::Json("abc"), portus::Json("2028/01/01"),
			portus::Json("2028-13-01T10:00:00Z")}) {
		CHECK(!parse(value));
	}
}
