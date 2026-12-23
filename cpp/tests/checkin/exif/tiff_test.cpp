// Reading the Exif fields out of TIFF data (checkin.md §7.9.2, §9.3, §9.7).
#include "checkin/exif/tiff.hpp"

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "support/photo_builder.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using namespace std::string_literals;
using aedilis::checkin::GeoPoint;
using aedilis::checkin::exif::ExifFields;

constexpr std::uint32_t kAscii = 2;
constexpr std::uint32_t kLong = 4;

ExifFields fields_of(const std::string& tiff) {
	return aedilis::checkin::exif::read_tiff_fields(bytes_of(tiff));
}

// One entry whose four value bytes are given as they are.
std::string entry(std::uint32_t tag, std::uint32_t type, std::uint32_t count, const std::string& value) {
	return u16_bytes(tag) + u16_bytes(type) + u32_bytes(count) + value;
}

std::string directory(const std::vector<std::string>& entries) {
	std::string out = u16_bytes(static_cast<std::uint32_t>(entries.size()));
	for (const std::string& item : entries) out += item;
	return out + u32_bytes(0);
}

const std::string kHeader = "MM"s + u16_bytes(42) + u32_bytes(8);

// The first directory points to the Exif directory right behind it, whose text values start at kTextAt.
constexpr std::uint32_t kExifAt = 8 + 2 + 12 + 4;
constexpr std::uint32_t kTextAt = kExifAt + 2 + 12 + 4;

std::string tiff_with_exif_entry(const std::string& exif_entry, const std::string& data = {}) {
	return kHeader + directory({entry(0x8769, kLong, 1, u32_bytes(kExifAt))}) + directory({exif_entry}) + data;
}

bool is_near(double actual, double expected) {
	return std::abs(actual - expected) < 0.000001;
}

// Only the GPS directory, with the two angles and their letters.
std::string tiff_with_place(const std::string& letter, std::uint32_t denominator) {
	constexpr std::uint32_t kGpsAt = kExifAt;
	constexpr std::uint32_t kAngleAt = kGpsAt + 2 + 4 * 12 + 4;
	std::string angle = u32_bytes(10) + u32_bytes(denominator);
	angle += u32_bytes(30) + u32_bytes(1) + u32_bytes(0) + u32_bytes(1);
	return kHeader + directory({entry(0x8825, kLong, 1, u32_bytes(kGpsAt))})
		+ directory({entry(1, kAscii, 2, letter + "\0\0\0"s), entry(2, 5, 3, u32_bytes(kAngleAt)),
			entry(3, kAscii, 2, letter + "\0\0\0"s), entry(4, 5, 3, u32_bytes(kAngleAt))})
		+ angle;
}

}

AEDILIS_TEST(tiff_fields_are_read_in_both_byte_orders) {
	for (const ByteOrder order : {ByteOrder::Big, ByteOrder::Little}) {
		const ExifFields fields =
			fields_of(build_tiff({"2026:10:05 10:00:00", "+09:00", GeoPoint{-33.8688, -70.6693}}, order));
		CHECK(fields.date_time_original == "2026:10:05 10:00:00");
		CHECK(fields.offset_time_original == "+09:00");
		CHECK(fields.place.has_value());
		CHECK(is_near(fields.place.value_or(GeoPoint()).lat, -33.8688));
		CHECK(is_near(fields.place.value_or(GeoPoint()).lon, -70.6693));
	}
	CHECK(fields_of(build_tiff({"2026:10:05 10:00:00", "", std::nullopt}))
		== (ExifFields{"2026:10:05 10:00:00", "", std::nullopt}));
}

AEDILIS_TEST(tiff_text_ends_at_the_first_nul_and_is_trimmed) {
	const std::string text = " 2026 \0hidden"s;
	const std::string tiff = tiff_with_exif_entry(
		entry(0x9003, kAscii, static_cast<std::uint32_t>(text.size()), u32_bytes(kTextAt)), text);
	CHECK(fields_of(tiff).date_time_original == "2026");
	CHECK(fields_of(tiff_with_exif_entry(entry(0x9003, kAscii, 3, "ab\0\0"s))).date_time_original == "ab");
}

AEDILIS_TEST(tiff_text_of_another_type_is_missing) {
	CHECK(fields_of(tiff_with_exif_entry(entry(0x9003, 7, 3, "ab\0\0"s))) == ExifFields());
	CHECK(fields_of(tiff_with_exif_entry(entry(0x9003, kAscii, 0, "ab\0\0"s))) == ExifFields());
}

// FLOAT and DOUBLE have no known size, so Node takes the four bytes themselves for the value.
AEDILIS_TEST(tiff_values_of_unknown_types_are_in_the_entry) {
	const std::string exif = directory({entry(0x9003, kAscii, 3, "ab\0\0"s)});
	for (const std::uint32_t type : {11U, 12U}) {
		const std::string pointer = entry(0x8769, type, 1000, u32_bytes(kExifAt));
		CHECK(fields_of(kHeader + directory({pointer}) + exif).date_time_original == "ab");
	}
	const std::string known_type = entry(0x8769, kLong, 1000, u32_bytes(kExifAt));
	CHECK(fields_of(kHeader + directory({known_type}) + exif) == ExifFields());
}

AEDILIS_TEST(tiff_angle_without_a_denominator_is_no_place) {
	CHECK(fields_of(tiff_with_place("N", 1)).place == (GeoPoint{10.5, 10.5}));
	CHECK(!fields_of(tiff_with_place("N", 0)).place);
}

AEDILIS_TEST(tiff_direction_letters_are_upper_case) {
	CHECK(fields_of(tiff_with_place("S", 1)).place == (GeoPoint{-10.5, 10.5}));
	CHECK(fields_of(tiff_with_place("W", 1)).place == (GeoPoint{10.5, -10.5}));
	CHECK(fields_of(tiff_with_place("s", 1)).place == (GeoPoint{10.5, 10.5}));
}

AEDILIS_TEST(tiff_that_contradicts_itself_has_no_fields) {
	const std::string valid = build_tiff({"2026:10:05 10:00:00", "+09:00", GeoPoint{35, 139}});
	CHECK(!(fields_of(valid) == ExifFields()));
	CHECK(fields_of("") == ExifFields());
	CHECK(fields_of("MM") == ExifFields());
	CHECK(fields_of("XX" + valid.substr(2)) == ExifFields());
	CHECK(fields_of("MM" + u16_bytes(43) + valid.substr(4)) == ExifFields());
	// Cut off: whatever is missing, nothing is left.
	CHECK(fields_of(valid.substr(0, valid.size() - 1)) == ExifFields());
	CHECK(fields_of(valid.substr(0, 20)) == ExifFields());
	// More than 1024 entries.
	CHECK(fields_of(kHeader + directory(std::vector<std::string>(1025, entry(1, 1, 1, "\0\0\0\0"s)))) == ExifFields());
}

AEDILIS_TEST(tiff_with_a_broken_exif_pointer_loses_the_place_as_well) {
	std::string tiff = build_tiff({"2026:10:05 10:00:00", "", GeoPoint{35, 139}});
	// The value of the first entry, which points to the Exif directory.
	tiff.replace(8 + 2 + 8, 4, u32_bytes(0xFFFFFF));
	CHECK(fields_of(tiff) == ExifFields());
}
