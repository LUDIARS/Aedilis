#pragma once
// The decimal IDs Discord gives users, servers and channels.
#include <cstddef>
#include <string_view>

namespace aedilis::meetings {

// Whether text consists of min_length to max_length digits. Without lengths: /^\d{17,20}$/, the IDs given out today.
[[nodiscard]] bool is_discord_id(std::string_view text, std::size_t min_length = 17,
	std::size_t max_length = 20) noexcept;

}
