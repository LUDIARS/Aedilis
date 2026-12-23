#include "checkin/exif/taken_at.hpp"

#include <algorithm>
#include <string>

#include "portus/text.hpp"

namespace aedilis::checkin::exif {

namespace {

constexpr std::string_view kDateTimeForm = "0000:00:00 00:00:00";
constexpr std::string_view kOffsetForm = "00:00";	// after the sign

// Whether text is form with any digits in place of its zeros.
bool has_form(std::string_view text, std::string_view form) noexcept {
	return std::ranges::equal(text, form, [](char actual, char expected) {
		return expected == '0' ? actual >= '0' && actual <= '9' : actual == expected;
	});
}

bool is_offset(std::string_view text) noexcept {
	return !text.empty() && (text.front() == '+' || text.front() == '-') && has_form(text.substr(1), kOffsetForm);
}

}

std::optional<std::int64_t> taken_at_ms(const ExifFields& fields, std::string_view default_offset) {
	if (!has_form(fields.date_time_original, kDateTimeForm)) return std::nullopt;
	// "2026:10:05 10:00:00" becomes "2026-10-05T10:00:00".
	std::string iso = fields.date_time_original;
	iso[4] = '-';
	iso[7] = '-';
	iso[10] = 'T';
	iso += is_offset(fields.offset_time_original) ? std::string_view(fields.offset_time_original) : default_offset;
	return portus::parse_iso8601_ms(iso);
}

}
