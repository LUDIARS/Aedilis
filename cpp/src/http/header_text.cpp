#include "http/header_text.hpp"

namespace aedilis::http {

bool is_latin1_space(char c) noexcept {
	const auto byte = static_cast<unsigned char>(c);
	return (byte >= 0x09 && byte <= 0x0D) || byte == 0x20 || byte == 0xA0;
}

std::string_view trim_latin1(std::string_view text) noexcept {
	while (!text.empty() && is_latin1_space(text.front())) text.remove_prefix(1);
	while (!text.empty() && is_latin1_space(text.back())) text.remove_suffix(1);
	return text;
}

std::string utf8_from_latin1(std::string_view bytes) {
	std::string out;
	out.reserve(bytes.size());
	for (const char c : bytes) {
		const auto byte = static_cast<unsigned char>(c);
		if (byte < 0x80) {
			out.push_back(c);
		} else {
			out.push_back(static_cast<char>(0xC0U | (byte >> 6U)));
			out.push_back(static_cast<char>(0x80U | (byte & 0x3FU)));
		}
	}
	return out;
}

std::optional<std::string> header_value(const portus::Headers& headers, std::string_view lower_name) {
	std::optional<std::string> value = headers.combined(lower_name);
	if (value && value->empty()) return std::nullopt;
	return value;
}

std::string cookie_header(const portus::Headers& headers) {
	std::string joined;
	bool first = true;
	for (const auto& [name, value] : headers.all()) {
		if (name != "cookie") continue;
		if (!first) joined += "; ";
		joined += value;
		first = false;
	}
	return joined;
}

}
