#include "runtime/local_time.hpp"

#include <chrono>
#include <ctime>

namespace aedilis::runtime {

namespace {

// std::chrono::year holds 16 bits.
constexpr std::int64_t kMaxWallMs = std::int64_t{30000} * 365 * 24 * 60 * 60 * 1000;
constexpr int kTmYearBase = 1900;

}

std::optional<std::int64_t> local_time_to_utc(std::int64_t wall_ms) {
	if (wall_ms > kMaxWallMs || wall_ms < -kMaxWallMs) return std::nullopt;
	using namespace std::chrono;
	const sys_time<milliseconds> wall{milliseconds(wall_ms)};
	const sys_seconds whole = floor<seconds>(wall);
	const sys_days day = floor<days>(whole);
	const year_month_day date(day);
	const hh_mm_ss time(whole - day);
	std::tm fields{};
	fields.tm_year = static_cast<int>(date.year()) - kTmYearBase;
	fields.tm_mon = static_cast<int>(static_cast<unsigned>(date.month())) - 1;
	fields.tm_mday = static_cast<int>(static_cast<unsigned>(date.day()));
	fields.tm_hour = static_cast<int>(time.hours().count());
	fields.tm_min = static_cast<int>(time.minutes().count());
	fields.tm_sec = static_cast<int>(time.seconds().count());
	fields.tm_isdst = -1;	// let the library decide
	fields.tm_wday = -1;	// set only on success: -1 is also a valid result
	const std::time_t utc = std::mktime(&fields);
	if (fields.tm_wday == -1) return std::nullopt;
	return static_cast<std::int64_t>(utc) * 1000 + (wall - whole).count();
}

}
