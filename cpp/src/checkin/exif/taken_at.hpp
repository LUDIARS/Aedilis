#pragma once
// When a photo was taken (exifTakenAtMs, checkin.md §7.9.4).
#include <cstdint>
#include <optional>
#include <string_view>

#include "checkin/exif/tiff.hpp"

namespace aedilis::checkin::exif {

// UTC milliseconds, or nullopt when the photo has no valid time. default_offset ("+09:00") applies when the camera
// wrote no offset or not in this form. An offset in this form that does not exist ("+24:00") makes the time invalid.
[[nodiscard]] std::optional<std::int64_t> taken_at_ms(const ExifFields& fields, std::string_view default_offset);

}
