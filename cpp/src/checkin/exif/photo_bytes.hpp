#pragma once
// Reads a photo at absolute offsets. The formats here are full of offsets that the photo itself supplies, so every
// read checks its range against the whole photo, as Node's Buffer does, and not against the box or segment it is in.
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <string_view>

#include "lorica/byte_order.hpp"
#include "lorica/byte_view.hpp"
#include "lorica/checked_integer.hpp"

namespace aedilis::checkin::exif {

// The photo contradicts itself. The functions that read a whole format turn this into "no Exif".
class UnreadablePhoto : public std::exception {
public:
	[[nodiscard]] const char* what() const noexcept override { return "unreadable photo"; }
};

// Offsets are 64-bit so that sums of 32-bit values from the photo cannot wrap around.
// Borrows the bytes.
class PhotoBytes {
public:
	PhotoBytes(lorica::byte_view bytes, lorica::byte_order order) noexcept : bytes_(bytes), order_(order) {}

	[[nodiscard]] std::uint64_t size() const noexcept { return bytes_.size(); }

	// Each throws UnreadablePhoto unless the bytes are all inside.
	[[nodiscard]] std::uint16_t u16(std::uint64_t at) const { return number<std::uint16_t>(at); }
	[[nodiscard]] std::uint32_t u32(std::uint64_t at) const { return number<std::uint32_t>(at); }
	[[nodiscard]] std::uint64_t u64(std::uint64_t at) const { return number<std::uint64_t>(at); }
	[[nodiscard]] lorica::byte_view range(std::uint64_t at, std::uint64_t length) const {
		const std::optional<lorica::byte_view> part = find_range(at, length);
		if (!part) throw UnreadablePhoto();
		return *part;
	}

	// nullopt outside the photo.
	[[nodiscard]] std::optional<std::uint8_t> find_byte(std::uint64_t at) const noexcept {
		const std::optional<lorica::byte_view> part = find_range(at, 1);
		if (!part) return std::nullopt;
		return part->read_big_endian<std::uint8_t>(0);
	}
	// Whether the bytes at an offset are exactly text. False when they reach outside the photo.
	[[nodiscard]] bool has_text(std::uint64_t at, std::string_view text) const noexcept {
		const std::optional<lorica::byte_view> part = find_range(at, text.size());
		return part && text_of(*part) == text;
	}

	// The bytes as characters, one for each.
	[[nodiscard]] static std::string_view text_of(lorica::byte_view part) noexcept {
		return {reinterpret_cast<const char*>(part.data()), part.size()};
	}

private:
	[[nodiscard]] std::optional<lorica::byte_view> find_range(std::uint64_t at, std::uint64_t length) const noexcept {
		const std::optional<std::size_t> offset = lorica::narrow<std::size_t>(at);
		const std::optional<std::size_t> size = lorica::narrow<std::size_t>(length);
		if (!offset || !size) return std::nullopt;
		return bytes_.subview(*offset, *size);
	}

	template<class Number>
	[[nodiscard]] Number number(std::uint64_t at) const {
		const std::optional<std::size_t> offset = lorica::narrow<std::size_t>(at);
		const std::optional<Number> value = offset ? bytes_.read<Number>(*offset, order_) : std::nullopt;
		if (!value) throw UnreadablePhoto();
		return *value;
	}

	lorica::byte_view bytes_;
	lorica::byte_order order_;
};

}
