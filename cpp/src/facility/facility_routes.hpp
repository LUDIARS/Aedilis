#pragma once
// /api/facilities: the facilities and the administrator's overlap switch (reservation.md §2.1).
#include <memory>
#include <vector>

#include "auth/authenticated_route.hpp"
#include "facility/facility.hpp"
#include "http/request_check.hpp"
#include "persistence/sql_session.hpp"
#include "portus/http.hpp"

namespace aedilis::facility {

// No pointer may be null.
struct FacilityServices {
	std::shared_ptr<persistence::SqlSession> database;
	std::shared_ptr<const FacilitySource> source;
	http::RequestCheck assert_active = &http::always_active;
};

// The handlers without their login, because GLab reaches the first two with a delegation. Each one that returns a
// facility first writes it to facility_cache. Database failures leave as exceptions (500).
[[nodiscard]] auth::AuthenticatedHandler list_facilities(FacilityServices services);
[[nodiscard]] auth::AuthenticatedHandler get_facility(FacilityServices services);
// Compose inside require_admin.
[[nodiscard]] auth::AuthenticatedHandler change_facility_overlap(FacilityServices services);

// The three rows for a direct login.
[[nodiscard]] std::vector<portus::RouteDef> facility_routes(const FacilityServices& services,
	const std::shared_ptr<const auth::TokenVerifier>& tokens);

}
