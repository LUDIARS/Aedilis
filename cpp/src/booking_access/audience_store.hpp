#pragma once
// booking_audience: the stored audience of a reservation or a meeting (auth.md §3).
#include <optional>
#include <string>

#include "booking_access/audience.hpp"
#include "persistence/sql_session.hpp"

namespace aedilis::booking_access {

enum class BookingResource {
	Reservation,
	Meeting,
};

// The audience somebody chose for the booking. nullopt without a row: the booking predates audiences.
// Throws persistence::DatabaseError.
[[nodiscard]] std::optional<BookingAudience> find_audience(persistence::SqlSession& session, BookingResource type,
	const std::string& id);

// find_audience, with public for a booking that predates audiences; the row is not created here.
[[nodiscard]] BookingAudience read_audience(persistence::SqlSession& session, BookingResource type,
	const std::string& id);

// Insert or replace. Call it in the transaction that writes the booking. Throws persistence::DatabaseError.
void save_audience(persistence::SqlSession& session, BookingResource type, const std::string& id,
	const BookingAudience& audience);

}
