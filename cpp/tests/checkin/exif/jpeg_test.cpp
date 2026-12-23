// Finding the Exif segment of a JPEG (checkin.md §7.9.1, §9.7).
#include "checkin/exif/jpeg.hpp"

#include <optional>
#include <string>

#include "support/photo_builder.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using namespace std::string_literals;

// The data as text, or "none".
std::string tiff_in(const std::string& photo) {
	const std::optional<lorica::byte_view> tiff =
		aedilis::checkin::exif::find_jpeg_tiff(bytes_of(photo));
	if (!tiff) return "none";
	return {reinterpret_cast<const char*>(tiff->data()), tiff->size()};
}

const std::string kStart = "\xFF\xD8";
const std::string kExif = jpeg_segment(0xE1, "Exif\0\0data"s);

}

AEDILIS_TEST(jpeg_exif_segment_is_found_behind_others) {
	CHECK(tiff_in(kStart + kExif) == "data");
	CHECK(tiff_in(kStart + jpeg_segment(0xE0, "JFIF") + jpeg_segment(0xE1, "http://ns.adobe.com/xap") + kExif) == "data");
	// The first one counts.
	CHECK(tiff_in(kStart + kExif + jpeg_segment(0xE1, "Exif\0\0other"s)) == "data");
}

AEDILIS_TEST(jpeg_padding_before_a_marker_is_skipped) {
	CHECK(tiff_in(kStart + "\xFF\xFF" + kExif) == "data");
}

AEDILIS_TEST(jpeg_search_ends_at_the_image_data) {
	CHECK(tiff_in(kStart + jpeg_segment(0xDA, "scan") + kExif) == "none");
	CHECK(tiff_in(kStart + "\xFF\xD9" + kExif) == "none");
}

// A restart marker has no length, but Node reads one after every marker.
AEDILIS_TEST(jpeg_restart_marker_is_read_like_a_segment) {
	CHECK(tiff_in(kStart + "\xFF\xD0" + kExif) == "none");
	CHECK(tiff_in(kStart + jpeg_segment(0xD0, "skipped") + kExif) == "data");
}

AEDILIS_TEST(jpeg_short_exif_segment_has_no_data) {
	// The length 2 covers only itself; the header follows outside the segment.
	CHECK(tiff_in(kStart + "\xFF\xE1\x00\x02"s + "Exif\0\0data"s).empty());
	CHECK(tiff_in(kStart + jpeg_segment(0xE1, "Exif\0\0"s)).empty());
}

AEDILIS_TEST(jpeg_with_broken_segments_has_no_exif) {
	CHECK(tiff_in("") == "none");
	CHECK(tiff_in("\xFF\xD8") == "none");
	CHECK(tiff_in("not a photo") == "none");
	CHECK(tiff_in(kStart + "\xFF\xE1\xFF\xFF" + "Exif") == "none");
	CHECK(tiff_in(kStart + "\xFF\xE0\x00\x01"s + kExif) == "none");
	CHECK(tiff_in(kStart + jpeg_segment(0xE0, "JFIF") + "x" + kExif) == "none");
}
