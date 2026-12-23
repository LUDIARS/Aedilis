// The Exif fields of whole photos (test/exif.test.ts, checkin.md §9.3).
#include "checkin/exif/photo_exif.hpp"

#include <cmath>
#include <optional>
#include <string>

#include "support/photo_builder.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using namespace std::string_literals;
using aedilis::checkin::GeoPoint;
using aedilis::checkin::exif::ExifFields;
using aedilis::checkin::exif::has_signature_of;
using aedilis::checkin::exif::PhotoType;
using aedilis::checkin::exif::read_photo_exif;

bool is_near(const std::optional<GeoPoint>& actual, const GeoPoint& expected) {
	return actual && std::abs(actual->lat - expected.lat) < 0.000001 && std::abs(actual->lon - expected.lon) < 0.000001;
}

}

AEDILIS_TEST(photo_exif_of_jpeg_and_heic) {
	const ExifFields jpeg = read_photo_exif(PhotoType::Jpeg,
		build_jpeg(ExifSpec{"2026:10:05 10:00:00", "+09:00", GeoPoint{35.681236, 139.767125}}));
	CHECK(jpeg.date_time_original == "2026:10:05 10:00:00");
	CHECK(jpeg.offset_time_original == "+09:00");
	CHECK(is_near(jpeg.place, {35.681236, 139.767125}));
	const ExifFields little = read_photo_exif(PhotoType::Jpeg,
		build_jpeg(ExifSpec{"2026:10:05 10:00:00", "", GeoPoint{-33.8688, -70.6693}}, ByteOrder::Little));
	CHECK(is_near(little.place, {-33.8688, -70.6693}));
	const std::string heic = build_heic({"2026:10:05 10:00:00", "+09:00", GeoPoint{35.0, 135.0}});
	CHECK(has_signature_of(PhotoType::Heic, heic));
	const ExifFields fields = read_photo_exif(PhotoType::Heic, heic);
	CHECK(fields.date_time_original == "2026:10:05 10:00:00");
	CHECK(is_near(fields.place, {35.0, 135.0}));
}

AEDILIS_TEST(photo_without_exif_or_cut_off_has_no_fields) {
	CHECK(read_photo_exif(PhotoType::Jpeg, build_jpeg(std::nullopt)) == ExifFields());
	const std::string jpeg = build_jpeg(ExifSpec{"2026:10:05 10:00:00", "", std::nullopt});
	CHECK(read_photo_exif(PhotoType::Jpeg, jpeg.substr(0, 40)) == ExifFields());
	CHECK(read_photo_exif(PhotoType::Heic, "not a photo") == ExifFields());
	CHECK(read_photo_exif(PhotoType::Jpeg, "") == ExifFields());
}

AEDILIS_TEST(photo_signature_must_match_the_type) {
	const std::string jpeg = build_jpeg(std::nullopt);
	CHECK(has_signature_of(PhotoType::Jpeg, jpeg));
	CHECK(!has_signature_of(PhotoType::Heic, jpeg));
	CHECK(!has_signature_of(PhotoType::Jpeg, build_heic({})));
	CHECK(has_signature_of(PhotoType::Heic, "\0\0\0\x0C""ftypheic"s));
	CHECK(!has_signature_of(PhotoType::Heic, "\0\0\0\x08""ftyp"s));	// too short
}
