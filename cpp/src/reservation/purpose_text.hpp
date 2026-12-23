#pragma once
// The purpose a change request asks for (reservation.md §7 P9).
#include <optional>
#include <string>

#include "portus/json.hpp"

namespace aedilis::reservation {

// The text to store, or nullopt to keep the current one (missing or null). Node does not check the type, so other
// values are stored in the text form its PostgreSQL driver gives them: String(value) for numbers and booleans,
// JSON for objects, a PostgreSQL array literal for arrays.
[[nodiscard]] std::optional<std::string> changed_purpose(const portus::Json& value);

}
