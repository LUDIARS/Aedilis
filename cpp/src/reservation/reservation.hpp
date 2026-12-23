#pragma once
// A booking of a facility for a span of time, as the reservation table holds it.
#include <cstdint>
#include <string>
#include <string_view>

namespace aedilis::reservation {

// The API only ever writes these two states.
inline constexpr std::string_view kConfirmed = "confirmed";
inline constexpr std::string_view kCancelled = "cancelled";

// [start_at, end_at) in UTC milliseconds. Spans that only touch do not overlap.
struct TimeSpan {
	std::int64_t start_at = 0;
	std::int64_t end_at = 0;

	[[nodiscard]] bool is_empty() const noexcept { return start_at >= end_at; }
	[[nodiscard]] bool operator==(const TimeSpan&) const = default;
};

struct Reservation {
	std::string id;
	std::string facility_id;
	std::string owner_user_id;	// Cernere's sub
	TimeSpan time;
	std::string purpose;
	std::string state;
	std::int64_t created_at = 0;
	std::int64_t updated_at = 0;

	[[nodiscard]] bool is_cancelled() const noexcept { return state == kCancelled; }
	[[nodiscard]] bool operator==(const Reservation&) const = default;
};

}
