#pragma once
// /api/meet (managedMeetRoutes; meet.md §2; README §2.1 rows 28–35).
#include <memory>
#include <vector>

#include "meet/meet_services.hpp"
#include "portus/http.hpp"

namespace aedilis::meet {

// services must not be null.
[[nodiscard]] std::vector<portus::RouteDef> meet_routes(const std::shared_ptr<const MeetServices>& services);

}
