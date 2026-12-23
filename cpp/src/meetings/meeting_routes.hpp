#pragma once
// /api/meetings (meetings-core.md §2; README §2.1 rows 36–59).
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "meetings/meeting_request.hpp"
#include "meetings/meeting_services.hpp"
#include "portus/http.hpp"

namespace aedilis::meetings {

// Every route in the order they are matched. The GLab delegation serves the same ones under its own path.
[[nodiscard]] std::span<const MeetingRoute> meeting_route_table() noexcept;

// The routes for browsers and for GLab's signed requests. services must not be null.
[[nodiscard]] std::vector<portus::RouteDef> meeting_routes(const std::shared_ptr<const MeetingServices>& services);

}
