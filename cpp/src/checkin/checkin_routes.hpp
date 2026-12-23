#pragma once
// /api/checkin* and /api/admin/gateways (checkin.md §2).
#include <memory>
#include <vector>

#include "auth/token_verifier.hpp"
#include "checkin/checkin_services.hpp"
#include "portus/http.hpp"

namespace aedilis::checkin {

// tokens must not be null. Install gps_admission with the GPS route: it limits the attempts.
[[nodiscard]] std::vector<portus::RouteDef> checkin_routes(const CheckinServices& services,
	const std::shared_ptr<const auth::TokenVerifier>& tokens);

}
