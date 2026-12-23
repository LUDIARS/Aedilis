// Local times against the C++ library's time zone database.
#include "runtime/local_time.hpp"

#include <chrono>
#include <limits>

#include "support/test.hpp"

AEDILIS_TEST(local_time_uses_the_time_zone_of_the_process) {
	using namespace std::chrono;
	// Noon is never skipped or repeated by a clock change.
	for (const year_month_day day : {2028y / 1 / 1, 2028y / 2 / 29, 2028y / 7 / 1, 1999y / 12 / 31}) {
		const local_time<milliseconds> wall = local_days(day) + 12h + 34min + 56s + 789ms;
		const auto expected = current_zone()->to_sys(wall, choose::earliest).time_since_epoch();
		CHECK(aedilis::runtime::local_time_to_utc(wall.time_since_epoch().count())
			== duration_cast<milliseconds>(expected).count());
	}
}

AEDILIS_TEST(local_time_outside_the_calendar_is_refused) {
	CHECK(!aedilis::runtime::local_time_to_utc(std::numeric_limits<std::int64_t>::max()));
	CHECK(!aedilis::runtime::local_time_to_utc(std::numeric_limits<std::int64_t>::min()));
}
