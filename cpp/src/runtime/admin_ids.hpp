#pragma once
// AEDILIS_ADMIN_IDS (runtime.md §2.1 step 3.5, §6.1): optional comma-separated Cernere user IDs.
#include <cstddef>
#include <functional>
#include <set>
#include <string>
#include <string_view>

namespace aedilis::runtime {

using AdminIds = std::set<std::string, std::less<>>;

// Entries beyond this count stop startup (Node has no limit; the list is operator-written and short).
inline constexpr std::size_t kMaxAdminIds = 10000;
inline constexpr std::string_view kTooManyAdminIdsMessage = "[aedilis] AEDILIS_ADMIN_IDS has too many entries";

// Split on ",", trim each entry (ECMAScript whitespace), drop empty entries and keep one of each.
// The number of pieces is charged to a Lorica input budget before each is stored; going over
// kMaxAdminIds throws StartupError with kTooManyAdminIdsMessage.
[[nodiscard]] AdminIds parse_admin_ids(std::string_view value);

}
