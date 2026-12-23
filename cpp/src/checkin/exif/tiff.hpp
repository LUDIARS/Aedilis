#pragma once
// The few Exif values the GPS check-in needs, from TIFF data (exif/tiff.ts, checkin.md §7.9.2).
#include <optional>
#include <string>

#include "checkin/geo_point.hpp"
#include "lorica/byte_view.hpp"

namespace aedilis::checkin::exif {

struct ExifFields {
	std::string date_time_original;		// "YYYY:MM:DD HH:MM:SS" as the camera wrote it, "" when missing
	std::string offset_time_original;	// "+09:00", "" when missing; cameras before Exif 2.31 do not write it
	std::optional<GeoPoint> place;		// personal data: never log or store it

	[[nodiscard]] bool operator==(const ExifFields&) const = default;
};

// No fields when the data is not TIFF or contradicts itself anywhere on the way to a field.
[[nodiscard]] ExifFields read_tiff_fields(lorica::byte_view tiff);

}
