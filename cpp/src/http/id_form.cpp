#include "http/id_form.hpp"

#include <algorithm>
#include <cstddef>

namespace aedilis::http {

bool has_id_form(std::string_view text) noexcept {
	constexpr std::size_t kLength = 36;
	return text.size() == kLength && std::ranges::all_of(text, [](char c) {
		return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F') || c == '-';
	});
}

}
