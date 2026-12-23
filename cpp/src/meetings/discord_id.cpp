#include "meetings/discord_id.hpp"

#include <algorithm>

namespace aedilis::meetings {

bool is_discord_id(std::string_view text, std::size_t min_length, std::size_t max_length) noexcept {
	const auto is_digit = [](char c) { return c >= '0' && c <= '9'; };
	return text.size() >= min_length && text.size() <= max_length && std::ranges::all_of(text, is_digit);
}

}
