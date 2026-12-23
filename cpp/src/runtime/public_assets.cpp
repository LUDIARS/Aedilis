#include "runtime/public_assets.hpp"

namespace aedilis::runtime {

std::vector<portus::StaticFile> public_assets() {
	const portus::HeaderList no_store = {{"Cache-Control", "no-store"}};
	return {
		{"index.html", {}},
		{"app.js", {}},
		{"app.js.map", {}},
		{"style.css", {}},
		{"checkin.html", no_store},
		{"checkin.js", no_store},
		{"checkin.js.map", {}},
		{"meetings.js.map", {}},
		{"manifest.webmanifest", {}},
		{"favicon.ico", {}},
		{"favicon.svg", {}},
		{"apple-touch-icon.png", {}},
	};
}

std::vector<portus::RouteDef> public_asset_routes(const std::filesystem::path& public_root) {
	portus::StaticFilesOptions options;
	options.root = public_root;
	options.files = public_assets();
	options.max_file_bytes = kMaxPublicAssetBytes;
	options.index_at_root = true;
	return portus::static_file_routes(options);
}

}
