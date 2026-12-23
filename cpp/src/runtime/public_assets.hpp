#pragma once
// The files under public/ the service hands out (runtime.md §2.7, stage0-portus.md D-3).
// The list is fixed at startup: GET and HEAD for exactly these files, and "/" for index.html.
// public/src (TypeScript sources) is never served. The meeting page and its assets have routes of their own with
// security headers (meetings/meeting_pages.hpp).
#include <cstddef>
#include <filesystem>
#include <vector>

#include "portus/http.hpp"
#include "portus/http_static.hpp"

namespace aedilis::runtime {

inline constexpr const char* kPublicDirectoryName = "public";
// The largest file today is under 100 KiB. Every request reads its file into memory, so the limit stays low.
inline constexpr std::size_t kMaxPublicAssetBytes = 1024 * 1024;

// The served files and their extra headers (/checkin.html and /checkin.js are Cache-Control: no-store).
[[nodiscard]] std::vector<portus::StaticFile> public_assets();

// The routes for public_assets() under public_root. Throws std::invalid_argument naming the file when one is
// missing, too large or a link: the web build (npm run build:web) must have run before the service starts.
[[nodiscard]] std::vector<portus::RouteDef> public_asset_routes(const std::filesystem::path& public_root);

}
