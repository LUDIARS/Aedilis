#include "checkin/exif/jpeg.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "checkin/exif/photo_bytes.hpp"

namespace aedilis::checkin::exif {

namespace {

using namespace std::string_view_literals;

constexpr std::string_view kStartOfImage = "\xFF\xD8\xFF"sv;
constexpr std::string_view kExifHeader = "Exif\0\0"sv;
constexpr std::uint8_t kPrefix = 0xFF;	// before every marker, and as padding
constexpr std::uint8_t kApp1 = 0xE1;
constexpr std::uint8_t kStartOfScan = 0xDA;
constexpr std::uint8_t kEndOfImage = 0xD9;
constexpr std::uint64_t kMarkerBytes = 2;
constexpr std::uint64_t kLengthBytes = 2;	// counted by the length itself

}

bool is_jpeg(lorica::byte_view photo) noexcept {
	return PhotoBytes(photo, lorica::byte_order::big_endian).has_text(0, kStartOfImage);
}

std::optional<lorica::byte_view> find_jpeg_tiff(lorica::byte_view photo) {
	if (!is_jpeg(photo)) return std::nullopt;
	const PhotoBytes bytes(photo, lorica::byte_order::big_endian);
	std::uint64_t at = kMarkerBytes;
	while (at + kMarkerBytes + kLengthBytes <= bytes.size()) {
		if (bytes.find_byte(at) != kPrefix) return std::nullopt;
		const std::optional<std::uint8_t> marker = bytes.find_byte(at + 1);
		if (marker == kPrefix) {
			++at;
			continue;
		}
		if (marker == kStartOfScan || marker == kEndOfImage) return std::nullopt;
		const std::uint16_t length = bytes.u16(at + kMarkerBytes);
		const std::uint64_t end = at + kMarkerBytes + length;
		if (length < kLengthBytes || end > bytes.size()) return std::nullopt;
		const std::uint64_t content = at + kMarkerBytes + kLengthBytes;
		// As in Node, the header may reach past a segment that is too short for it. The data is then empty.
		if (marker == kApp1 && bytes.has_text(content, kExifHeader)) {
			const std::uint64_t tiff = content + kExifHeader.size();
			return bytes.range(tiff, end > tiff ? end - tiff : 0);
		}
		at = end;
	}
	return std::nullopt;
}

}
