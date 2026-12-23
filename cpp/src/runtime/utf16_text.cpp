#include "runtime/utf16_text.hpp"

#include <cstddef>
#include <cstdint>

namespace aedilis::runtime {

namespace {

constexpr char32_t kReplacement = 0xFFFD;

bool is_high_surrogate(char16_t unit) { return unit >= 0xD800 && unit <= 0xDBFF; }
bool is_low_surrogate(char16_t unit) { return unit >= 0xDC00 && unit <= 0xDFFF; }

void append_utf8(std::string& out, char32_t code_point) {
	const auto byte = [&out](std::uint32_t value) { out.push_back(static_cast<char>(static_cast<unsigned char>(value))); };
	const std::uint32_t cp = code_point;
	if (cp < 0x80) {
		byte(cp);
	} else if (cp < 0x800) {
		byte(0xC0U | (cp >> 6));
		byte(0x80U | (cp & 0x3FU));
	} else if (cp < 0x10000) {
		byte(0xE0U | (cp >> 12));
		byte(0x80U | ((cp >> 6) & 0x3FU));
		byte(0x80U | (cp & 0x3FU));
	} else {
		byte(0xF0U | (cp >> 18));
		byte(0x80U | ((cp >> 12) & 0x3FU));
		byte(0x80U | ((cp >> 6) & 0x3FU));
		byte(0x80U | (cp & 0x3FU));
	}
}

}

std::string utf8_from_utf16(std::u16string_view units) {
	std::string out;
	out.reserve(units.size());
	for (std::size_t i = 0; i < units.size(); ++i) {
		const char16_t unit = units[i];
		if (is_high_surrogate(unit) && i + 1 < units.size() && is_low_surrogate(units[i + 1])) {
			const char32_t high = static_cast<char32_t>(unit) - 0xD800U;
			const char32_t low = static_cast<char32_t>(units[i + 1]) - 0xDC00U;
			append_utf8(out, 0x10000U + (high << 10) + low);
			++i;
		} else if (is_high_surrogate(unit) || is_low_surrogate(unit)) {
			append_utf8(out, kReplacement);
		} else {
			append_utf8(out, static_cast<char32_t>(unit));
		}
	}
	return out;
}

}
