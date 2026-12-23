#pragma once
// The pages of the meetings and their addresses (pages.ts; meetings-core.md §2.7). /meeting/{uuid} is the address
// people share; the older /meetings?meeting={uuid} leads there.
#include <filesystem>
#include <vector>

#include "portus/http.hpp"

namespace aedilis::meetings {

// The pages, their script and their styles. Nothing here may be cached or framed, and no address is passed on as a
// referrer: the link to a meeting is what lets people see it. public_root is <cwd>/public.
// Throws std::invalid_argument naming the file when one is missing.
[[nodiscard]] std::vector<portus::RouteDef> meeting_page_routes(const std::filesystem::path& public_root);

}
