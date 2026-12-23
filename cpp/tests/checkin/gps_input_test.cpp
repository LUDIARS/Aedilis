// The form of a GPS check-in (test/gps-checkin-route.test.ts, checkin.md §7.6, §9.5).
#include "checkin/gps_input.hpp"

#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "support/multipart_form.hpp"
#include "support/photo_builder.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::checkin;
using namespace aedilis::testing;

const std::string& jpeg() {
	static const std::string kJpeg = build_jpeg(std::nullopt);
	return kJpeg;
}

// A form whose fields and photo a test may replace.
struct Form {
	std::map<std::string, std::string> fields{{"locationStatement", "statement"}, {"lat", "35.5"}, {"lon", "139.5"},
		{"accuracyM", "12"}, {"positionAt", "1000"}};
	std::string photo_type = "image/jpeg";
	std::string photo = jpeg();
	std::string body;	// the input borrows it

	[[nodiscard]] std::expected<GpsInput, GpsRefusal> read() {
		MultipartForm form;
		for (const auto& [name, value] : fields) form.field(name, value);
		if (!photo_type.empty()) form.file("photo", photo_type, photo);
		body = form.body();
		return read_gps_input(kMultipartType, body, [](std::int64_t wall_ms) { return wall_ms - 9 * 3'600'000; });
	}
};

std::expected<GpsInput, GpsRefusal> read_with(const std::string& name, const std::string& value) {
	Form form;
	form.fields[name] = value;
	return form.read();
}

bool is_refused(const std::expected<GpsInput, GpsRefusal>& input, GpsRefusal refusal) {
	return !input && input.error() == refusal;
}

std::expected<GpsInput, GpsRefusal> read_photo(std::string_view type, std::string photo) {
	Form form;
	form.photo_type = type;
	form.photo = std::move(photo);
	return form.read();
}

}

AEDILIS_TEST(gps_form_is_read) {
	Form form;
	form.fields["locationStatement"] = " statement\r\n";
	const std::expected<GpsInput, GpsRefusal> input = form.read();
	CHECK(input.has_value());
	if (!input) return;
	CHECK(input->location_statement == "statement");
	CHECK(input->place == (GeoPoint{35.5, 139.5}));
	CHECK(input->accuracy_m == 12);
	CHECK(input->measured_at == 1000);
	CHECK(input->photo_type == exif::PhotoType::Jpeg);
	CHECK(input->photo == jpeg());
}

AEDILIS_TEST(gps_form_photo_type_is_not_case_sensitive) {
	CHECK(read_photo("IMAGE/Jpeg", jpeg()).has_value());
}

AEDILIS_TEST(gps_form_accepts_heic) {
	const std::expected<GpsInput, GpsRefusal> input = read_photo("image/heic", build_heic({}));
	CHECK(input && input->photo_type == exif::PhotoType::Heic);
}

AEDILIS_TEST(gps_form_reads_times_as_numbers_or_iso_text) {
	CHECK(read_with("positionAt", "1970-01-01T00:00:01Z")->measured_at == 1000);
	CHECK(read_with("positionAt", "1970-01-01T09:00:01")->measured_at == 1000);	// local time
	CHECK(read_with("positionAt", "1.5")->measured_at == 1.5);
	CHECK(is_refused(read_with("positionAt", "yesterday"), GpsRefusal::InvalidInput));
	CHECK(is_refused(read_with("positionAt", "Infinity"), GpsRefusal::InvalidInput));
}

AEDILIS_TEST(gps_form_with_impossible_fields_is_refused) {
	const std::map<std::string, std::vector<std::string>> refused{
		{"locationStatement", {"", " "}},
		{"lat", {"", "91", "-90.1", "x", "NaN"}},
		{"lon", {"", "-181", "180.1", "1e400"}},
		{"accuracyM", {"", "0", "-1"}},
		{"positionAt", {"", " "}},
	};
	for (const auto& [name, values] : refused) {
		for (const std::string& value : values) {
			CHECK(is_refused(read_with(name, value), GpsRefusal::InvalidInput));
		}
		Form form;
		form.fields.erase(name);
		CHECK(is_refused(form.read(), GpsRefusal::InvalidInput));
	}
	CHECK(read_with("lat", "-90").has_value());
	CHECK(read_with("lon", "180").has_value());
}

AEDILIS_TEST(gps_form_needs_a_photo_file) {
	CHECK(is_refused(read_photo("", ""), GpsRefusal::InvalidInput));
	const std::string as_text = MultipartForm().field("photo", "text").body();
	CHECK(is_refused(read_gps_input(kMultipartType, as_text, {}), GpsRefusal::InvalidInput));
}

AEDILIS_TEST(gps_form_photo_must_be_what_it_claims) {
	CHECK(is_refused(read_photo("image/png", "\x89PNG"), GpsRefusal::PhotoInvalid));
	CHECK(is_refused(read_photo("image/jpeg", "not a jpeg"), GpsRefusal::PhotoInvalid));
	CHECK(is_refused(read_photo("image/jpeg", ""), GpsRefusal::PhotoInvalid));
	CHECK(is_refused(read_photo("image/heic", jpeg()), GpsRefusal::PhotoInvalid));
}

AEDILIS_TEST(gps_form_photo_has_at_most_10_mib) {
	std::string largest = jpeg();
	largest.resize(kMaxPhotoBytes);
	CHECK(read_photo("image/jpeg", largest).has_value());
	largest.push_back('\0');
	CHECK(is_refused(read_photo("image/jpeg", largest), GpsRefusal::PhotoInvalid));
	// Node looks at the other fields first.
	Form form;
	form.photo = largest;
	form.fields["lat"] = "x";
	CHECK(is_refused(form.read(), GpsRefusal::InvalidInput));
}

AEDILIS_TEST(gps_form_of_another_type_is_refused) {
	CHECK(is_refused(read_gps_input("application/json", "{}", {}), GpsRefusal::InvalidInput));
	CHECK(is_refused(read_gps_input("", "", {}), GpsRefusal::InvalidInput));
	CHECK(is_refused(read_gps_input(kMultipartType, "no parts", {}), GpsRefusal::InvalidInput));
}
