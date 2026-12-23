#pragma once
// What the bodies of POST and PATCH /api/reservations ask for, checked without I/O (reservation.md §2.2, §7 P10).
// The audience is checked separately, because it depends on the caller.
#include <cstdint>
#include <expected>
#include <optional>
#include <string>

#include "portus/http.hpp"
#include "portus/json.hpp"
#include "portus/text.hpp"
#include "reservation/reservation.hpp"

namespace aedilis::reservation {

struct NewBooking {
	std::string facility_id;	// not looked up yet
	TimeSpan time;
	std::string purpose;
};

// The booking, or the 400 or 404 reply for the first problem: no facility, an unreadable time, an empty time, a
// facility ID that is not a string.
[[nodiscard]] std::expected<NewBooking, portus::Reply> read_new_booking(const portus::Json& body,
	const portus::LocalTimeToUtc& local_to_utc);

// The ends of a booking that a change moves; nullopt keeps an end.
struct TimeChange {
	std::optional<std::int64_t> start_at;
	std::optional<std::int64_t> end_at;

	[[nodiscard]] TimeSpan applied_to(const TimeSpan& current) const noexcept {
		return {start_at.value_or(current.start_at), end_at.value_or(current.end_at)};
	}
};

// The change, or the 400 reply for an unreadable time. null is not a time.
[[nodiscard]] std::expected<TimeChange, portus::Reply> read_time_change(const portus::Json& body,
	const portus::LocalTimeToUtc& local_to_utc);

// 400 for a time whose start is not before its end.
[[nodiscard]] portus::Reply empty_time_reply();

}
