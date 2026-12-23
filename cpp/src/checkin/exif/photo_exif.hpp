#pragma once
// The photo formats of the GPS check-in (exif/index.ts, checkin.md §7.9.0).
#include <string_view>

#include "checkin/exif/tiff.hpp"

namespace aedilis::checkin::exif {

enum class PhotoType { Jpeg, Heic };

// Whether the bytes begin as a photo of the type, so that a wrong Content-Type is noticed.
[[nodiscard]] bool has_signature_of(PhotoType type, std::string_view photo) noexcept;

// No fields when the photo has no Exif data or cannot be read.
[[nodiscard]] ExifFields read_photo_exif(PhotoType type, std::string_view photo);

}
