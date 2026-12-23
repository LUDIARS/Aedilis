#include "checkin/exif/photo_exif.hpp"

#include <cstddef>
#include <optional>

#include "checkin/exif/heic.hpp"
#include "checkin/exif/jpeg.hpp"
#include "lorica/byte_view.hpp"

namespace aedilis::checkin::exif {

namespace {

// The bytes of a photo, without copying them. The caller has limited the size.
lorica::byte_view view_of(std::string_view photo) noexcept {
	return *lorica::byte_view::make(reinterpret_cast<const std::byte*>(photo.data()), photo.size(), photo.size());
}

}

bool has_signature_of(PhotoType type, std::string_view photo) noexcept {
	if (photo.empty()) return false;
	return type == PhotoType::Jpeg ? is_jpeg(view_of(photo)) : is_heic(view_of(photo));
}

ExifFields read_photo_exif(PhotoType type, std::string_view photo) {
	if (photo.empty()) return {};
	const std::optional<lorica::byte_view> tiff =
		type == PhotoType::Jpeg ? find_jpeg_tiff(view_of(photo)) : find_heic_tiff(view_of(photo));
	return tiff ? read_tiff_fields(*tiff) : ExifFields{};
}

}
