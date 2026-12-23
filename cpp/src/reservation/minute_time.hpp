#pragma once
// Times in booking requests, in whole minutes (parseMinute, reservation.md §7 P1).
#include <cstdint>
#include <optional>

#include "portus/json.hpp"
#include "portus/text.hpp"

namespace aedilis::reservation {

// UTC milliseconds of an ISO 8601 text, with seconds cut off towards the past. Without an offset the time is local.
// nullopt for anything else: other types, numbers included, and the formats only V8's Date.parse knows.
[[nodiscard]] std::optional<std::int64_t> parse_minute(const portus::Json& value,
	const portus::LocalTimeToUtc& local_to_utc);

}
