// When a photo was taken (checkin.md §7.9.4, §9.3, §9.7).
#include "checkin/exif/taken_at.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include "support/test.hpp"

namespace {

constexpr std::int64_t kOneOClockUtc = 1'791'162'000'000;	// 2026-10-05T01:00:00Z
constexpr std::int64_t kDayMs = 86'400'000;

std::optional<std::int64_t> taken_at(std::string date_time, std::string offset = {}) {
	return aedilis::checkin::exif::taken_at_ms({std::move(date_time), std::move(offset), std::nullopt}, "+09:00");
}

}

AEDILIS_TEST(photo_time_uses_the_offset_of_the_camera) {
	CHECK(taken_at("2026:10:05 01:00:00", "+00:00") == kOneOClockUtc);
	CHECK(taken_at("2026:10:04 20:00:00", "-05:00") == kOneOClockUtc);
}

AEDILIS_TEST(photo_time_without_an_offset_is_japanese) {
	CHECK(taken_at("2026:10:05 10:00:00") == kOneOClockUtc);
	for (const char* const other_form : {"Z", "+9:00", "+0900", "09:00", "+09:00 "}) {
		CHECK(taken_at("2026:10:05 10:00:00", other_form) == kOneOClockUtc);
	}
}

AEDILIS_TEST(photo_time_that_does_not_exist_is_none) {
	CHECK(!taken_at(""));
	CHECK(!taken_at("0000:00:00 00:00:00"));
	CHECK(!taken_at("2026-10-05 10:00"));
	CHECK(!taken_at("2026:13:05 10:00:00"));
	CHECK(!taken_at("2026:10:05 10:00:00", "+24:00"));
	CHECK(!taken_at("    :  :     :  :  "));	// what cameras without a clock write
}

AEDILIS_TEST(photo_time_carries_over_as_in_javascript) {
	CHECK(taken_at("2026:02:30 09:00:00") == taken_at("2026:03:02 09:00:00"));
	CHECK(taken_at("2026:10:05 24:00:00") == taken_at("2026:10:06 00:00:00"));
	CHECK(taken_at("2026:10:06 10:00:00") == kOneOClockUtc + kDayMs);
}
