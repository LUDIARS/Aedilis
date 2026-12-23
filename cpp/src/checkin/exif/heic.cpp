#include "checkin/exif/heic.hpp"

#include <cstdint>
#include <string_view>

#include "checkin/exif/photo_bytes.hpp"

namespace aedilis::checkin::exif {

namespace {

constexpr std::uint64_t kMinPhotoBytes = 12;
constexpr std::uint64_t kBoxHeader = 8;		// size and type
constexpr std::uint64_t kLongBoxHeader = 16;	// with a 64-bit size
constexpr std::uint64_t kVersionAndFlags = 4;	// at the start of a "full" box
constexpr std::uint64_t kTiffOffsetBytes = 4;	// at the start of the Exif item

// A box without its header, as offsets in the photo.
struct Box {
	std::uint64_t type_at = 0;
	std::uint64_t start = 0;
	std::uint64_t end = 0;
};

// The boxes between two offsets, one after another. Ends at the first one that does not fit.
class BoxReader {
public:
	BoxReader(const PhotoBytes& bytes, std::uint64_t from, std::uint64_t to) noexcept
		: bytes_(bytes), at_(from), to_(to) {}

	[[nodiscard]] std::optional<Box> next() {
		if (at_ + kBoxHeader > to_) return std::nullopt;
		std::uint64_t size = bytes_.u32(at_);
		std::uint64_t header = kBoxHeader;
		if (size == 1) {
			if (at_ + kLongBoxHeader > to_) return std::nullopt;
			size = bytes_.u64(at_ + kBoxHeader);
			header = kLongBoxHeader;
		} else if (size == 0) {
			size = to_ - at_;
		}
		if (size < header || size > to_ - at_) return std::nullopt;
		const Box box{.type_at = at_ + 4, .start = at_ + header, .end = at_ + size};
		at_ += size;
		return box;
	}

	// The first box of a type from here on.
	[[nodiscard]] std::optional<Box> next(std::string_view type) {
		while (const std::optional<Box> box = next()) {
			if (bytes_.has_text(box->type_at, type)) return box;
		}
		return std::nullopt;
	}

private:
	const PhotoBytes& bytes_;
	std::uint64_t at_;
	std::uint64_t to_;
};

// The ID of the first item of type "Exif" in the item information box.
std::optional<std::uint32_t> find_exif_item(const PhotoBytes& bytes, const Box& items) {
	const std::uint64_t count_bytes = bytes.find_byte(items.start) == 0 ? 2 : 4;
	BoxReader entries(bytes, items.start + kVersionAndFlags + count_bytes, items.end);
	while (const std::optional<Box> entry = entries.next("infe")) {
		const std::optional<std::uint8_t> version = bytes.find_byte(entry->start);
		if (version && *version < 2) continue;	// older entries have no item type
		const bool has_short_id = version == 2;
		const std::uint64_t id_at = entry->start + kVersionAndFlags;
		const std::uint32_t id = has_short_id ? bytes.u16(id_at) : bytes.u32(id_at);
		const std::uint64_t type_at = id_at + (has_short_id ? 2 : 4) + 2;	// after the protection index
		if (bytes.has_text(type_at, "Exif")) return id;
	}
	return std::nullopt;
}

struct Extent {
	std::uint64_t offset = 0;
	std::uint64_t length = 0;
};

// Reads the items of the item location box one after another.
class LocationReader {
public:
	LocationReader(const PhotoBytes& bytes, const Box& locations) : bytes_(bytes) {
		const std::optional<std::uint8_t> version = bytes.find_byte(locations.start);
		has_construction_ = version == 1 || version == 2;
		at_ = locations.start + kVersionAndFlags;
		const std::uint16_t sizes = bytes.u16(at_);
		at_ += 2;
		offset_bytes_ = (sizes >> 12) & 0xF;
		length_bytes_ = (sizes >> 8) & 0xF;
		base_bytes_ = (sizes >> 4) & 0xF;
		index_bytes_ = has_construction_ ? sizes & 0xF : 0;
		id_bytes_ = version && *version < 2 ? 2 : 4;
		remaining_ = read_id();
	}

	// Where an item is, or nullopt when it is missing, has no extent or is not simply at an offset in the file.
	[[nodiscard]] std::optional<Extent> find(std::uint32_t wanted) {
		for (; remaining_ > 0; --remaining_) {
			const bool is_wanted = read_id() == wanted;
			const bool is_in_file = !has_construction_ || (read_u16() & 0xF) == 0;
			at_ += 2;	// data reference index
			const std::uint64_t base = read_sized(base_bytes_);
			const std::optional<Extent> first = read_extents(read_u16());
			if (!is_wanted) continue;
			if (!first || !is_in_file) return std::nullopt;
			const std::optional<std::uint64_t> offset = lorica::checked_add(base, first->offset);
			if (!offset) return std::nullopt;
			return Extent{.offset = *offset, .length = first->length};
		}
		return std::nullopt;
	}

private:
	[[nodiscard]] std::uint16_t read_u16() {
		const std::uint16_t value = bytes_.u16(at_);
		at_ += 2;
		return value;
	}

	[[nodiscard]] std::uint32_t read_id() {
		const std::uint32_t value = id_bytes_ == 2 ? bytes_.u16(at_) : bytes_.u32(at_);
		at_ += id_bytes_;
		return value;
	}

	[[nodiscard]] std::uint64_t read_sized(std::uint64_t size) {
		std::uint64_t value = 0;
		if (size == 4) {
			value = bytes_.u32(at_);
		} else if (size == 8) {
			value = bytes_.u64(at_);
		} else if (size != 0) {
			throw UnreadablePhoto();
		}
		at_ += size;
		return value;
	}

	// The first of count extents. The others are skipped, but they must be inside the photo as well.
	[[nodiscard]] std::optional<Extent> read_extents(std::uint64_t count) {
		if (count == 0) return std::nullopt;
		const std::uint64_t start = at_;
		at_ += index_bytes_;
		Extent first;
		first.offset = read_sized(offset_bytes_);
		first.length = read_sized(length_bytes_);
		at_ = start + count * (index_bytes_ + offset_bytes_ + length_bytes_);
		const bool has_content = offset_bytes_ + length_bytes_ > 0;
		if (has_content && at_ > bytes_.size()) throw UnreadablePhoto();
		return first;
	}

	const PhotoBytes& bytes_;
	std::uint64_t at_ = 0;
	std::uint64_t offset_bytes_ = 0;
	std::uint64_t length_bytes_ = 0;
	std::uint64_t base_bytes_ = 0;
	std::uint64_t index_bytes_ = 0;
	std::uint64_t id_bytes_ = 0;
	std::uint32_t remaining_ = 0;
	bool has_construction_ = false;
};

std::optional<lorica::byte_view> find_tiff(const PhotoBytes& bytes) {
	const std::optional<Box> meta = BoxReader(bytes, 0, bytes.size()).next("meta");
	if (!meta) return std::nullopt;
	const std::uint64_t children = meta->start + kVersionAndFlags;
	const std::optional<Box> items = BoxReader(bytes, children, meta->end).next("iinf");
	const std::optional<Box> locations = BoxReader(bytes, children, meta->end).next("iloc");
	if (!items || !locations) return std::nullopt;
	const std::optional<std::uint32_t> item = find_exif_item(bytes, *items);
	if (!item) return std::nullopt;
	const std::optional<Extent> extent = LocationReader(bytes, *locations).find(*item);
	if (!extent || extent->length < kTiffOffsetBytes) return std::nullopt;
	// Throws when the item reaches outside the photo.
	const lorica::byte_view content = bytes.range(extent->offset, extent->length);
	const std::uint64_t tiff_at = kTiffOffsetBytes + bytes.u32(extent->offset);
	if (tiff_at >= content.size()) return std::nullopt;
	return bytes.range(extent->offset + tiff_at, content.size() - tiff_at);
}

}

bool is_heic(lorica::byte_view photo) noexcept {
	return photo.size() >= kMinPhotoBytes
		&& PhotoBytes(photo, lorica::byte_order::big_endian).has_text(4, "ftyp");
}

std::optional<lorica::byte_view> find_heic_tiff(lorica::byte_view photo) {
	if (!is_heic(photo)) return std::nullopt;
	const PhotoBytes bytes(photo, lorica::byte_order::big_endian);
	try {
		return find_tiff(bytes);
	} catch (const UnreadablePhoto&) {
		return std::nullopt;
	}
}

}
