#pragma once
// A reservation as the API shows it (decorate, reservation.md §7 P7).
#include <optional>
#include <string>

#include "booking_access/audience.hpp"
#include "persistence/sql_session.hpp"
#include "portus/json.hpp"
#include "reservation/reservation.hpp"

namespace aedilis::reservation {

// What other tables add to a reservation. A name is missing when it has not been cached.
struct ReservationDetails {
	booking_access::BookingAudience audience;
	std::optional<std::string> meeting_id;
	std::optional<std::string> facility_name;
	std::optional<std::string> owner_display_name;
};

// Throws persistence::DatabaseError.
[[nodiscard]] ReservationDetails read_details(persistence::SqlSession& session, const Reservation& reservation,
	booking_access::BookingAudience audience);

// The columns in table order, then visibility, group, meeting_id, facility_name and owner_display_name.
[[nodiscard]] portus::Json reservation_json(const Reservation& reservation, const ReservationDetails& details);

// For visitors who are not logged in: the same without owner_user_id and owner_display_name.
[[nodiscard]] portus::Json public_reservation_json(const Reservation& reservation, const ReservationDetails& details);

// reservation_json with everything read from the database. Throws persistence::DatabaseError.
[[nodiscard]] portus::Json reservation_view(persistence::SqlSession& session, const Reservation& reservation);

}
