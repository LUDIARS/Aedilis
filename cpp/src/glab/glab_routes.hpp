#pragma once
// /api/integrations/glab (glab.md §2; README §2.1 rows 60–84). Use it together with glab_admission.
#include <memory>
#include <vector>

#include "glab/glab_services.hpp"
#include "portus/http.hpp"

namespace aedilis::glab {

// services must not be null.
[[nodiscard]] std::vector<portus::RouteDef> glab_routes(const std::shared_ptr<const GlabServices>& services);

}
