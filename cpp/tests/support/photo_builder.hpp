#pragma once
// The smallest JPEG and HEIC files with Exif data (test/fixtures/photo-exif.ts). They hold no picture.
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "checkin/geo_point.hpp"
#include "lorica/byte_view.hpp"

namespace aedilis::testing {

enum class ByteOrder { Big, Little };

struct ExifSpec {
	std::string date_time_original;		// "" leaves the field out
	std::string offset_time_original;
	std::optional<checkin::GeoPoint> place;
};

// The bytes of a file. Borrows it.
[[nodiscard]] inline lorica::byte_view bytes_of(std::string_view file) noexcept {
	return *lorica::byte_view::make(reinterpret_cast<const std::byte*>(file.data()), file.size(), file.size());
}

// One number in the byte order.
[[nodiscard]] std::string u16_bytes(std::uint32_t value, ByteOrder order = ByteOrder::Big);
[[nodiscard]] std::string u32_bytes(std::uint32_t value, ByteOrder order = ByteOrder::Big);

// An ISOBMFF box, and one with a version and no flags.
[[nodiscard]] std::string box(std::string_view type, std::string_view content);
[[nodiscard]] std::string full_box(std::string_view type, int version, std::string_view content);

// "Exif\0\0", as it stands before the TIFF data.
[[nodiscard]] std::string exif_header();

[[nodiscard]] std::string build_tiff(const ExifSpec& spec, ByteOrder order = ByteOrder::Big);

// A JPEG segment: marker, length, content.
[[nodiscard]] std::string jpeg_segment(unsigned char marker, std::string_view content);

// Every file has other bytes. Without a spec the JPEG has no Exif segment.
[[nodiscard]] std::string build_jpeg(const std::optional<ExifSpec>& spec, ByteOrder order = ByteOrder::Big);
[[nodiscard]] std::string build_heic(const ExifSpec& spec);

// A time as a camera at the offset writes it: "YYYY:MM:DD HH:MM:SS".
[[nodiscard]] std::string exif_date_time(std::int64_t time_ms, int offset_minutes = 540);

// The latitude that many metres further north.
[[nodiscard]] double latitude_north_of(double latitude, double metres);

}
