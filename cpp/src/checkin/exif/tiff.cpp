#include "checkin/exif/tiff.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <string_view>

#include "checkin/exif/photo_bytes.hpp"
#include "http/header_text.hpp"

namespace aedilis::checkin::exif {

namespace {

constexpr std::uint64_t kHeaderBytes = 8;
constexpr std::uint16_t kTiffNumber = 42;
constexpr std::uint16_t kMaxEntries = 1024;
constexpr std::uint64_t kEntryBytes = 12;
constexpr std::uint64_t kInlineBytes = 4;	// a value this short is in the entry itself

constexpr std::uint16_t kTypeAscii = 2;
constexpr std::uint16_t kTypeRational = 5;
constexpr std::uint64_t kRationalBytes = 8;

constexpr std::uint16_t kExifDirectory = 0x8769;
constexpr std::uint16_t kGpsDirectory = 0x8825;
constexpr std::uint16_t kDateTimeOriginal = 0x9003;
constexpr std::uint16_t kOffsetTimeOriginal = 0x9011;
constexpr std::uint16_t kGpsLatitudeRef = 1;
constexpr std::uint16_t kGpsLatitude = 2;
constexpr std::uint16_t kGpsLongitudeRef = 3;
constexpr std::uint16_t kGpsLongitude = 4;

struct Entry {
	std::uint16_t type = 0;
	std::uint32_t count = 0;
	std::uint64_t value_at = 0;
};

using Directory = std::map<std::uint16_t, Entry>;

// Bytes of one value. Types that Node does not know count as 0, which makes them inline.
std::uint64_t type_bytes(std::uint16_t type) noexcept {
	switch (type) {
	case 1: case 2: case 7: return 1;
	case 3: return 2;
	case 4: case 9: return 4;
	case 5: case 10: return kRationalBytes;
	default: return 0;
	}
}

Directory read_directory(const PhotoBytes& bytes, std::uint64_t at) {
	const std::uint16_t count = bytes.u16(at);
	if (count > kMaxEntries) throw UnreadablePhoto();
	Directory directory;
	for (std::uint64_t i = 0; i < count; ++i) {
		const std::uint64_t entry_at = at + 2 + i * kEntryBytes;
		Entry entry;
		const std::uint16_t tag = bytes.u16(entry_at);
		entry.type = bytes.u16(entry_at + 2);
		entry.count = bytes.u32(entry_at + 4);
		const bool is_inline = type_bytes(entry.type) * entry.count <= kInlineBytes;
		entry.value_at = is_inline ? entry_at + 8 : bytes.u32(entry_at + 8);
		directory[tag] = entry;	// the last of several wins
	}
	return directory;
}

const Entry* find_entry(const Directory& directory, std::uint16_t tag) {
	const auto found = directory.find(tag);
	return found == directory.end() ? nullptr : &found->second;
}

// The directory another one points to. As in Node, the type and the count of the pointer do not matter.
Directory follow(const PhotoBytes& bytes, const Entry& pointer) {
	return read_directory(bytes, bytes.u32(pointer.value_at));
}

// Empty when the entry is missing, is not text or is blank.
std::string_view read_text(const PhotoBytes& bytes, const Entry* entry) {
	if (!entry || entry->type != kTypeAscii || entry->count == 0) return {};
	const std::string_view text = PhotoBytes::text_of(bytes.range(entry->value_at, entry->count));
	return http::trim_latin1(text.substr(0, text.find('\0')));
}

// Degrees, minutes and seconds as decimal degrees.
std::optional<double> read_degrees(const PhotoBytes& bytes, const Entry* entry) {
	constexpr std::array<double, 3> kPartsPerDegree = {1, 60, 3600};
	if (!entry || entry->type != kTypeRational || entry->count < kPartsPerDegree.size()) return std::nullopt;
	double degrees = 0;
	std::uint64_t at = entry->value_at;
	for (const double parts : kPartsPerDegree) {
		const std::uint32_t numerator = bytes.u32(at);
		const std::uint32_t denominator = bytes.u32(at + 4);
		if (denominator == 0) return std::nullopt;
		degrees += static_cast<double>(numerator) / denominator / parts;
		at += kRationalBytes;
	}
	return degrees;
}

std::optional<GeoPoint> read_place(const PhotoBytes& bytes, const Directory& gps) {
	const std::optional<double> lat = read_degrees(bytes, find_entry(gps, kGpsLatitude));
	const std::optional<double> lon = read_degrees(bytes, find_entry(gps, kGpsLongitude));
	if (!lat || !lon) return std::nullopt;
	const bool is_south = read_text(bytes, find_entry(gps, kGpsLatitudeRef)) == "S";
	const bool is_west = read_text(bytes, find_entry(gps, kGpsLongitudeRef)) == "W";
	return GeoPoint{.lat = is_south ? -*lat : *lat, .lon = is_west ? -*lon : *lon};
}

std::optional<lorica::byte_order> byte_order_of(lorica::byte_view tiff) {
	const PhotoBytes bytes(tiff, lorica::byte_order::big_endian);
	if (bytes.has_text(0, "II")) return lorica::byte_order::little_endian;
	if (bytes.has_text(0, "MM")) return lorica::byte_order::big_endian;
	return std::nullopt;
}

ExifFields read_fields(const PhotoBytes& bytes) {
	ExifFields fields;
	const Directory main = read_directory(bytes, bytes.u32(4));
	if (const Entry* const pointer = find_entry(main, kExifDirectory)) {
		const Directory exif = follow(bytes, *pointer);
		fields.date_time_original = read_text(bytes, find_entry(exif, kDateTimeOriginal));
		fields.offset_time_original = read_text(bytes, find_entry(exif, kOffsetTimeOriginal));
	}
	if (const Entry* const pointer = find_entry(main, kGpsDirectory)) {
		fields.place = read_place(bytes, follow(bytes, *pointer));
	}
	return fields;
}

}

ExifFields read_tiff_fields(lorica::byte_view tiff) {
	const std::optional<lorica::byte_order> order = byte_order_of(tiff);
	if (tiff.size() < kHeaderBytes || !order) return {};
	const PhotoBytes bytes(tiff, *order);
	try {
		if (bytes.u16(2) != kTiffNumber) return {};
		return read_fields(bytes);
	} catch (const UnreadablePhoto&) {
		return {};
	}
}

}
