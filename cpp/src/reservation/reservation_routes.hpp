#pragma once
// /api/reservations for a direct login (reservation.md §2.2).
#include <memory>
#include <vector>

#include "auth/token_verifier.hpp"
#include "portus/http.hpp"
#include "reservation/reservation_services.hpp"

namespace aedilis::reservation {

// tokens must not be null.
[[nodiscard]] std::vector<portus::RouteDef> reservation_routes(const ReservationServices& services,
	const std::shared_ptr<const auth::TokenVerifier>& tokens);

}
