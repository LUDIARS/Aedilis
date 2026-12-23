// Finding the Exif item of a HEIC photo (checkin.md §7.9.3, §9.7).
#include "checkin/exif/heic.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "support/photo_builder.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using namespace std::string_literals;

// The data as text, or "none".
std::string tiff_in(const std::string& photo) {
	const std::optional<lorica::byte_view> tiff =
		aedilis::checkin::exif::find_heic_tiff(bytes_of(photo));
	if (!tiff) return "none";
	return {reinterpret_cast<const char*>(tiff->data()), tiff->size()};
}

const std::string kType = box("ftyp", "heic\0\0\0\0mif1heic"s);
const std::string kItem = u32_bytes(6) + exif_header() + "data";

std::string item_entry(std::string_view type = "Exif", std::uint32_t id = 1) {
	return full_box("infe", 2, (u16_bytes(id) + u16_bytes(0)).append(type).append(1, '\0'));
}

std::string item_info(const std::string& entries = item_entry()) {
	return full_box("iinf", 0, u16_bytes(1) + entries);
}

std::string u64_bytes(std::uint64_t value) {
	return u32_bytes(static_cast<std::uint32_t>(value >> 32)) + u32_bytes(static_cast<std::uint32_t>(value));
}

// A photo whose location box is made by locate(offset of the item).
template<class Locate>
std::string photo_with(const std::string& info, Locate locate) {
	const auto meta = [&](std::uint32_t offset) { return full_box("meta", 0, info + locate(offset)); };
	const std::size_t item_at = kType.size() + meta(0).size() + 8;
	return kType + meta(static_cast<std::uint32_t>(item_at)) + box("mdat", kItem);
}

std::string extent(std::uint32_t offset) {
	return u32_bytes(offset) + u32_bytes(static_cast<std::uint32_t>(kItem.size()));
}

// Version 0 with 32-bit offsets and lengths, as build_heic writes it.
std::string plain_location(std::uint32_t offset) {
	return full_box("iloc", 0, "\x44\0"s + u16_bytes(1) + u16_bytes(1) + u16_bytes(0) + u16_bytes(1) + extent(offset));
}

// Version 1 or 2 with a construction method.
std::string built_location(int version, std::uint32_t method, std::uint32_t offset) {
	const auto id = [version](std::uint32_t value) { return version < 2 ? u16_bytes(value) : u32_bytes(value); };
	return full_box("iloc", version,
		"\x44\0"s + id(1) + id(1) + u16_bytes(method) + u16_bytes(0) + u16_bytes(1) + extent(offset));
}

}

AEDILIS_TEST(heic_exif_item_is_found) {
	CHECK(tiff_in(photo_with(item_info(), &plain_location)) == "data");
	CHECK(tiff_in(photo_with(item_info(item_entry("hvc1", 7) + item_entry()), &plain_location)) == "data");
}

AEDILIS_TEST(heic_versions_of_the_item_information) {
	const std::string long_count = full_box("iinf", 1, u32_bytes(1) + item_entry());
	CHECK(tiff_in(photo_with(long_count, &plain_location)) == "data");
	const std::string long_id = full_box("infe", 3, u32_bytes(1) + u16_bytes(0) + "Exif\0"s);
	CHECK(tiff_in(photo_with(item_info(long_id), &plain_location)) == "data");
	const std::string without_type = full_box("infe", 1, u16_bytes(1) + u16_bytes(0) + "Exif\0"s);
	CHECK(tiff_in(photo_with(item_info(without_type), &plain_location)) == "none");
}

AEDILIS_TEST(heic_item_must_be_at_an_offset_in_the_file) {
	for (const int version : {1, 2}) {
		CHECK(tiff_in(photo_with(item_info(),
			[version](std::uint32_t offset) { return built_location(version, 0, offset); })) == "data");
		CHECK(tiff_in(photo_with(item_info(),
			[version](std::uint32_t offset) { return built_location(version, 1, offset); })) == "none");
	}
}

AEDILIS_TEST(heic_sizes_of_offsets_are_0_4_or_8) {
	const auto with_long_base = [](std::uint32_t offset) {
		return full_box("iloc", 0, "\x44\x80"s + u16_bytes(1) + u16_bytes(1) + u16_bytes(0) + u64_bytes(offset - 1)
			+ u16_bytes(1) + extent(1));
	};
	CHECK(tiff_in(photo_with(item_info(), with_long_base)) == "data");
	const auto with_short_offset = [](std::uint32_t offset) {
		return full_box("iloc", 0, "\x24\0"s + u16_bytes(1) + u16_bytes(1) + u16_bytes(0) + u16_bytes(1)
			+ u16_bytes(offset) + u32_bytes(static_cast<std::uint32_t>(kItem.size())));
	};
	CHECK(tiff_in(photo_with(item_info(), with_short_offset)) == "none");
}

AEDILIS_TEST(heic_boxes_may_have_a_long_size_or_reach_to_the_end) {
	const std::string inner = std::string(4, '\0') + item_info();
	const auto meta = [&](std::uint32_t offset) { return inner + plain_location(offset); };
	const std::string long_head = u32_bytes(1) + "meta";
	const std::size_t long_size = 16 + meta(0).size();
	const std::size_t item_at = kType.size() + long_size + 8;
	CHECK(tiff_in(kType + long_head + u64_bytes(long_size) + meta(static_cast<std::uint32_t>(item_at))
		+ box("mdat", kItem)) == "data");
	// Here the item comes first, and the box around it has no size.
	const std::string before = kType + box("mdat", kItem);
	CHECK(tiff_in(before + u32_bytes(0) + "meta" + meta(static_cast<std::uint32_t>(kType.size() + 8))) == "data");
}

AEDILIS_TEST(heic_that_contradicts_itself_has_no_exif) {
	CHECK(tiff_in("") == "none");
	CHECK(tiff_in("not a photo") == "none");
	CHECK(tiff_in(kType) == "none");
	CHECK(tiff_in(photo_with("", &plain_location)) == "none");
	CHECK(tiff_in(photo_with(item_info(), [](std::uint32_t) { return std::string(); })) == "none");
	const std::string whole = photo_with(item_info(), &plain_location);
	CHECK(tiff_in(whole.substr(0, whole.size() - 1)) == "none");
	// The item is there but its TIFF data would start behind it.
	const auto short_item = [](std::uint32_t offset) {
		return full_box("iloc", 0, "\x44\0"s + u16_bytes(1) + u16_bytes(1) + u16_bytes(0) + u16_bytes(1)
			+ u32_bytes(offset) + u32_bytes(10));
	};
	CHECK(tiff_in(photo_with(item_info(), short_item)) == "none");
}

// 65535 items with 65535 extents of no bytes each: Node counts through all of them.
AEDILIS_TEST(heic_empty_extents_do_not_cost_time) {
	constexpr std::uint32_t kItems = 65535;
	std::string items;
	for (std::uint32_t i = 0; i < kItems; ++i) items += u16_bytes(2) + u16_bytes(0) + u16_bytes(0xFFFF);
	const auto location = [&items](std::uint32_t) {
		return full_box("iloc", 0, "\0\0"s + u16_bytes(kItems) + items);
	};
	const std::string photo = photo_with(item_info(), location);
	const auto start = std::chrono::steady_clock::now();
	CHECK(tiff_in(photo) == "none");
	CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(1));
}
