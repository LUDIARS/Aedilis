#pragma once
// The lines the service logs once it listens (runtime.md §2.9).
#include <string>
#include <vector>

#include "runtime/service_settings.hpp"

namespace aedilis::runtime {

// Eight lines in Node's order and wording. bound_port is the port actually listened on. The client ID is an
// identifier and is printed as in Node; no secret is in ServiceSettings.
[[nodiscard]] std::vector<std::string> startup_banner(const ServiceSettings& settings, int bound_port);

}
