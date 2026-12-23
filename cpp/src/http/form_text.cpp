#include "http/form_text.hpp"

namespace aedilis::http {

namespace {

bool is_kept(char c) noexcept {
	return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '*' || c == '-'
		|| c == '.' || c == '_';
}

void append_encoded(std::string& out, std::string_view text) {
	constexpr std::string_view kDigits = "0123456789ABCDEF";
	for (const char c : text) {
		if (is_kept(c)) {
			out.push_back(c);
		} else if (c == ' ') {
			out.push_back('+');
		} else {
			const auto byte = static_cast<unsigned char>(c);
			out.push_back('%');
			out.push_back(kDigits[byte >> 4U]);
			out.push_back(kDigits[byte & 0x0FU]);
		}
	}
}

}

std::string form_text(std::initializer_list<FormField> fields) {
	std::string out;
	for (const FormField& field : fields) {
		if (!out.empty()) out.push_back('&');
		append_encoded(out, field.name);
		out.push_back('=');
		append_encoded(out, field.value);
	}
	return out;
}

}
