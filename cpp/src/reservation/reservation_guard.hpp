#pragma once
// What every answer below /api/reservations has in common (the router's middleware and onError, reservation.md §2.0).
#include <stdexcept>

#include "portus/http.hpp"

namespace aedilis::reservation {

// Another booking took the time while this one was being written: 409.
class ReservationConflict : public std::runtime_error {
public:
	ReservationConflict() : std::runtime_error("reservation conflict") {}
};

// A change no longer fits the current booking, whose time would become empty: 400.
class EmptyBookingTime : public std::runtime_error {
public:
	EmptyBookingTime() : std::runtime_error("empty booking time") {}
};

[[nodiscard]] portus::Reply conflict_reply();

// next with "Cache-Control: private, no-store" on every answer. The two exceptions above get their replies; every
// other exception is 503 {"error":"booking_access_unavailable"} without details, also one from the login. Wrap the
// whole handler, login included.
[[nodiscard]] portus::Handler guard_reservations(portus::Handler next);

}
