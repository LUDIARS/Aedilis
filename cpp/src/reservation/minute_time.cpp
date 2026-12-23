#include "reservation/minute_time.hpp"

#include <chrono>

namespace aedilis::reservation {

std::optional<std::int64_t> parse_minute(const portus::Json& value, const portus::LocalTimeToUtc& local_to_utc) {
	if (!value.is_string()) return std::nullopt;
	const std::optional<std::int64_t> parsed = portus::parse_iso8601_ms(value.as_string(), local_to_utc);
	if (!parsed) return std::nullopt;
	const std::chrono::milliseconds exact(*parsed);
	return std::chrono::milliseconds(std::chrono::floor<std::chrono::minutes>(exact)).count();
}

}
