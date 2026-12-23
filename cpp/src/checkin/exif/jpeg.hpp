#pragma once
// Finds the Exif data of a JPEG (exif/jpeg.ts, checkin.md §7.9.1).
#include <optional>

#include "lorica/byte_view.hpp"

namespace aedilis::checkin::exif {

[[nodiscard]] bool is_jpeg(lorica::byte_view photo) noexcept;

// The TIFF data in the first Exif segment, possibly empty. nullopt when there is none before the image data.
[[nodiscard]] std::optional<lorica::byte_view> find_jpeg_tiff(lorica::byte_view photo);

}
