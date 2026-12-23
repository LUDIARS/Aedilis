#pragma once
// Finds the Exif data of a HEIC photo, which is a tree of boxes (ISOBMFF; exif/heic.ts, checkin.md §7.9.3).
#include <optional>

#include "lorica/byte_view.hpp"

namespace aedilis::checkin::exif {

[[nodiscard]] bool is_heic(lorica::byte_view photo) noexcept;

// The TIFF data of the first Exif item, never empty. nullopt when there is none, when it is stored in another way
// than at an offset in the file, or when the boxes contradict themselves. The time is proportional to the size of
// the photo: a list of empty extents, over which Node iterates, is skipped at once.
[[nodiscard]] std::optional<lorica::byte_view> find_heic_tiff(lorica::byte_view photo);

}
