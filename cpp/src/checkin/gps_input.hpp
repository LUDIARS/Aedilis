#pragma once
// The form of a GPS check-in: the gateway's statement, the place the phone measured and a photo
// (gps-input.ts, checkin.md §7.6).
#include <cstddef>
#include <expected>
#include <string>
#include <string_view>

#include "checkin/exif/photo_exif.hpp"
#include "checkin/geo_point.hpp"
#include "checkin/gps_refusal.hpp"
#include "portus/text.hpp"

namespace aedilis::checkin {

inline constexpr std::size_t kMaxPhotoBytes = 10 * 1024 * 1024;

struct GpsInput {
	std::string location_statement;	// not verified yet
	GeoPoint place;
	double accuracy_m = 0;			// more than 0
	double measured_at = 0;			// milliseconds by the phone's clock
	exif::PhotoType photo_type = exif::PhotoType::Jpeg;
	std::string_view photo;			// borrows the request body. Personal data: never log or store it
};

// Read the multipart/form-data body. measured_at may be a number of milliseconds or an ISO 8601 text; local_to_utc
// is for texts without an offset. Refuses with InvalidInput, or PhotoInvalid when only the photo is wrong.
[[nodiscard]] std::expected<GpsInput, GpsRefusal> read_gps_input(std::string_view content_type, std::string_view body,
	const portus::LocalTimeToUtc& local_to_utc);

}
