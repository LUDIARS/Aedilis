#pragma once
// The handlers that book, change and cancel (reservation.md §2.2 R5–R7), without login and guard_reservations.
// The order of their checks is part of the API. Checks before the transaction are for a quick answer; the same
// checks inside it, under the lock of every writer, are the ones that count.
#include "auth/authenticated_route.hpp"
#include "reservation/reservation_services.hpp"

namespace aedilis::reservation {

// The owner is always the caller.
[[nodiscard]] auth::AuthenticatedHandler post_reservation(ReservationServices services);

// Only the owner may change a reservation, not an administrator.
[[nodiscard]] auth::AuthenticatedHandler patch_reservation(ReservationServices services);

// The owner or an administrator. An administrator who is not the owner sees only the ID and the new state.
[[nodiscard]] auth::AuthenticatedHandler delete_reservation(ReservationServices services);

}
