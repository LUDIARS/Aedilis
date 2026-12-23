#include "support/photo_builder.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

#include "portus/crypto.hpp"
#include "portus/util.hpp"

namespace aedilis::testing {

namespace {

using namespace std::string_literals;

constexpr std::uint32_t kAscii = 2;
constexpr std::uint32_t kLong = 4;
constexpr std::uint32_t kRational = 5;
constexpr std::size_t kRandomBytes = 16;

struct Entry {
	std::uint32_t tag = 0;
	std::uint32_t type = 0;
	std::uint32_t count = 0;
	std::string data;
};

std::string integer_bytes(std::uint32_t value, int size, ByteOrder order) {
	std::string out;
	for (int i = 0; i < size; ++i) out.push_back(static_cast<char>((value >> (8 * i)) & 0xFFU));
	if (order == ByteOrder::Big) std::ranges::reverse(out);
	return out;
}

Entry ascii_entry(std::uint32_t tag, const std::string& text) {
	return {tag, kAscii, static_cast<std::uint32_t>(text.size() + 1), text + '\0'};
}

// Degrees, minutes and seconds with six decimal places.
Entry angle_entry(std::uint32_t tag, double degrees, ByteOrder order) {
	constexpr std::uint32_t kSecondParts = 1'000'000;
	const double size = std::abs(degrees);
	const double whole_degrees = std::floor(size);
	const double whole_minutes = std::floor((size - whole_degrees) * 60);
	const double seconds = ((size - whole_degrees) * 60 - whole_minutes) * 60;
	std::string data;
	for (const std::uint32_t part : {static_cast<std::uint32_t>(whole_degrees), 1U,
			static_cast<std::uint32_t>(whole_minutes), 1U,
			static_cast<std::uint32_t>(std::lround(seconds * kSecondParts)), kSecondParts}) {
		data += u32_bytes(part, order);
	}
	return {tag, kRational, 3, std::move(data)};
}

std::size_t ifd_size(std::size_t entries) {
	return 2 + 12 * entries + 4;
}

// Writes directories whose longer values follow all of them.
class TiffWriter {
public:
	TiffWriter(ByteOrder order, std::size_t data_offset) : order_(order), data_offset_(data_offset) {}

	void add_directory(const std::vector<Entry>& entries) {
		directories_ += u16_bytes(static_cast<std::uint32_t>(entries.size()), order_);
		for (const Entry& entry : entries) {
			directories_ += u16_bytes(entry.tag, order_) + u16_bytes(entry.type, order_) + u32_bytes(entry.count, order_);
			if (entry.data.size() <= 4) {
				directories_ += entry.data + std::string(4 - entry.data.size(), '\0');
				continue;
			}
			directories_ += u32_bytes(static_cast<std::uint32_t>(data_offset_ + data_.size()), order_);
			data_ += entry.data;
		}
		directories_ += u32_bytes(0, order_);
	}

	[[nodiscard]] std::string finish() const {
		return (order_ == ByteOrder::Little ? "II"s : "MM"s) + u16_bytes(42, order_) + u32_bytes(8, order_)
			+ directories_ + data_;
	}

private:
	const ByteOrder order_;
	const std::size_t data_offset_;
	std::string directories_;
	std::string data_;
};

}

std::string u16_bytes(std::uint32_t value, ByteOrder order) {
	return integer_bytes(value, 2, order);
}

std::string u32_bytes(std::uint32_t value, ByteOrder order) {
	return integer_bytes(value, 4, order);
}

std::string box(std::string_view type, std::string_view content) {
	return u32_bytes(static_cast<std::uint32_t>(content.size() + 8)).append(type).append(content);
}

std::string full_box(std::string_view type, int version, std::string_view content) {
	return box(type, std::string{static_cast<char>(version), '\0', '\0', '\0'}.append(content));
}

std::string exif_header() {
	return "Exif\0\0"s;
}

std::string build_tiff(const ExifSpec& spec, ByteOrder order) {
	std::vector<Entry> exif;
	if (!spec.date_time_original.empty()) exif.push_back(ascii_entry(0x9003, spec.date_time_original));
	if (!spec.offset_time_original.empty()) exif.push_back(ascii_entry(0x9011, spec.offset_time_original));
	std::vector<Entry> gps;
	if (spec.place) {
		gps = {ascii_entry(0x0001, spec.place->lat < 0 ? "S" : "N"), angle_entry(0x0002, spec.place->lat, order),
			ascii_entry(0x0003, spec.place->lon < 0 ? "W" : "E"), angle_entry(0x0004, spec.place->lon, order)};
	}
	const std::size_t exif_offset = 8 + ifd_size(spec.place ? 2 : 1);
	const std::size_t gps_offset = exif_offset + ifd_size(exif.size());
	std::vector<Entry> first{{0x8769, kLong, 1, u32_bytes(static_cast<std::uint32_t>(exif_offset), order)}};
	if (spec.place) first.push_back({0x8825, kLong, 1, u32_bytes(static_cast<std::uint32_t>(gps_offset), order)});
	TiffWriter writer(order, gps_offset + (spec.place ? ifd_size(gps.size()) : 0));
	writer.add_directory(first);
	writer.add_directory(exif);
	if (spec.place) writer.add_directory(gps);
	return writer.finish();
}

std::string jpeg_segment(unsigned char marker, std::string_view content) {
	return std::string{'\xFF', static_cast<char>(marker)}
		.append(u16_bytes(static_cast<std::uint32_t>(content.size() + 2))).append(content);
}

std::string build_jpeg(const std::optional<ExifSpec>& spec, ByteOrder order) {
	std::string photo = "\xFF\xD8" + jpeg_segment(0xE0, "JFIF\0\x01\x01\0\0\x01\0\x01\0\0"s);
	if (spec) photo += jpeg_segment(0xE1, exif_header() + build_tiff(*spec, order));
	photo += jpeg_segment(0xFE, portus::random_bytes(kRandomBytes));
	photo += jpeg_segment(0xDA, std::string(10, '\0'));
	return photo + "\xFF\xD9";
}

std::string build_heic(const ExifSpec& spec) {
	const std::string type = box("ftyp", "heic\0\0\0\0mif1heic"s);
	const std::string item = u32_bytes(6) + exif_header() + build_tiff(spec);
	const std::string item_info = full_box("iinf", 0,
		u16_bytes(1) + full_box("infe", 2, u16_bytes(1) + u16_bytes(0) + "Exif\0"s));
	const auto meta = [&](std::size_t item_offset) {
		return full_box("meta", 0, item_info + full_box("iloc", 0, "\x44\0"s + u16_bytes(1) + u16_bytes(1) + u16_bytes(0)
			+ u16_bytes(1) + u32_bytes(static_cast<std::uint32_t>(item_offset))
			+ u32_bytes(static_cast<std::uint32_t>(item.size()))));
	};
	const std::string filler = box("free", portus::random_bytes(kRandomBytes));
	const std::size_t item_offset = type.size() + meta(0).size() + filler.size() + 8;
	return type + meta(item_offset) + filler + box("mdat", item);
}

std::string exif_date_time(std::int64_t time_ms, int offset_minutes) {
	constexpr std::int64_t kMinuteMs = 60'000;
	const std::string iso = portus::iso_time(time_ms + offset_minutes * kMinuteMs);
	std::string date = iso.substr(0, 10);
	std::ranges::replace(date, '-', ':');
	return date + " " + iso.substr(11, 8);
}

double latitude_north_of(double latitude, double metres) {
	constexpr double kEarthRadiusM = 6'371'008.8;
	return latitude + metres / kEarthRadiusM * (180 / std::numbers::pi);
}

}
