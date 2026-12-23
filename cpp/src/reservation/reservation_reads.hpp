#pragma once
// The handlers that read reservations (reservation.md §2.2 R1–R4), without login and guard_reservations.
#include "auth/authenticated_route.hpp"
#include "portus/http.hpp"
#include "reservation/reservation_services.hpp"

namespace aedilis::reservation {

// What a client may rely on: groupContextVersion 1.
[[nodiscard]] portus::Reply reservation_capabilities(portus::RequestContext& ctx, const auth::AuthIdentity& caller);

// For everybody. Only reservations somebody has made public; older ones without an audience are left out.
[[nodiscard]] portus::Handler list_public_reservations(ReservationServices services);

// What the caller may see, by ?facility=, ?from= and ?to=. An unreadable time is ignored.
[[nodiscard]] auth::AuthenticatedHandler list_visible_reservations(ReservationServices services);

[[nodiscard]] auth::AuthenticatedHandler list_own_reservations(ReservationServices services);

}
