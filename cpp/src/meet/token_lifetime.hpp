#pragma once
// How long an access token of Google lives (meet.md §7.8).
#include <cstdint>
#include <optional>
#include <string>

#include "portus/json.hpp"

namespace aedilis::meet {

// The expires_in of an answer, in seconds. nullopt unless it is a positive, finite number.
[[nodiscard]] std::optional<double> read_lifetime(const portus::Json& answer);

// The moment the token ends, as Date.prototype.toISOString writes it. Throws std::out_of_range beyond the year 275760.
[[nodiscard]] std::string expiry_time(std::int64_t now_ms, double lifetime_seconds);

}
