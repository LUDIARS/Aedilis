#pragma once
// The reservation table (reservation.md §3.3). Reservations are never deleted, only cancelled.
// Every function throws persistence::DatabaseError.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "persistence/sql_session.hpp"
#include "reservation/reservation.hpp"

namespace aedilis::reservation {

// Every condition that is set must hold. A reservation matches from/to when it overlaps that time.
struct ReservationFilter {
	std::optional<std::string> facility_id;
	std::optional<std::int64_t> from;
	std::optional<std::int64_t> to;
};

[[nodiscard]] std::optional<Reservation> find_reservation(persistence::SqlSession& session, std::string_view id);

// Without cancelled ones, the earliest start first, at most 500.
[[nodiscard]] std::vector<Reservation> list_reservations(persistence::SqlSession& session,
	const ReservationFilter& filter = {});

// Without cancelled ones, the latest start first, at most 200.
[[nodiscard]] std::vector<Reservation> list_reservations_of(persistence::SqlSession& session,
	std::string_view user_id);

// Whether a reservation that is not cancelled overlaps the time in the same facility. The reservation with
// ignored_id does not count. Only the answer inside the transaction that writes is binding.
[[nodiscard]] bool has_conflict(persistence::SqlSession& session, std::string_view facility_id, const TimeSpan& time,
	std::string_view ignored_id = {});

// The confirmed reservation of the person that covers the moment in the facility, the latest start first.
[[nodiscard]] std::optional<std::string> find_confirmed_reservation_id(persistence::SqlSession& session,
	std::string_view user_id, std::string_view facility_id, std::int64_t at_ms);

// Store a confirmed reservation with a new ID.
[[nodiscard]] Reservation insert_reservation(persistence::SqlSession& session, std::string facility_id,
	std::string owner_user_id, const TimeSpan& time, std::string purpose, std::int64_t now_ms);

// Write the time, the purpose, the state and updated_at of a reservation that was read in the same transaction.
void save_reservation(persistence::SqlSession& session, const Reservation& reservation);

// The meeting that booked the reservation. Such a reservation is changed only through its meeting.
[[nodiscard]] std::optional<std::string> meeting_of_reservation(persistence::SqlSession& session,
	std::string_view id);

}
