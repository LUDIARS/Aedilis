#include "meetings/meeting_pages.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>

#include "http/node_reply.hpp"
#include "portus/http_static.hpp"
#include "runtime/public_assets.hpp"

namespace aedilis::meetings {

namespace {

constexpr const char* kPage = "meetings.html";
constexpr int kPermanentRedirect = 308;

portus::HeaderList page_headers() {
	return {
		{"Referrer-Policy", "no-referrer"},
		{"X-Frame-Options", "DENY"},
		{"X-Content-Type-Options", "nosniff"},
		{"Cache-Control", "no-store"},
	};
}

// A UUID in any letter case.
bool is_uuid(std::string_view text) {
	constexpr std::array<std::size_t, 4> kDashes = {8, 13, 18, 23};
	constexpr std::size_t kLength = 36;
	if (text.size() != kLength) return false;
	for (std::size_t i = 0; i < text.size(); ++i) {
		const char c = text[i];
		const bool is_dash_place = std::ranges::find(kDashes, i) != kDashes.end();
		const bool is_hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
		if (is_dash_place ? c != '-' : !is_hex) return false;
	}
	return true;
}

portus::Reply redirect_to(std::string location) {
	portus::HeaderList headers = page_headers();
	headers.emplace_back("Location", std::move(location));
	return {kPermanentRedirect, "", std::move(headers)};
}

portus::Reply invalid_address() {
	return http::text_reply("会議URLが不正です", 404, page_headers());
}

portus::Reply redirect_to_meeting(const std::string& id) {
	return is_uuid(id) ? redirect_to("/meeting/" + id) : invalid_address();
}

// The meeting an older address names.
std::optional<std::string> queried_meeting(const portus::RequestContext& ctx) {
	std::optional<std::string> id = ctx.query_first("meeting");
	if (id && id->empty()) return std::nullopt;
	return id;
}

portus::Reply redirect_to_canonical(portus::RequestContext& ctx) {
	const std::optional<std::string> id = queried_meeting(ctx);
	return id ? redirect_to_meeting(*id) : redirect_to("/meetings");
}

}

std::vector<portus::RouteDef> meeting_page_routes(const std::filesystem::path& public_root) {
	portus::StaticFilesOptions options;
	options.root = public_root;
	options.max_file_bytes = runtime::kMaxPublicAssetBytes;
	for (const char* const file : {"meetings.js", "meetings.css", "meetings-controls.css"}) {
		options.files.push_back({file, page_headers()});
	}
	const portus::Handler page = portus::static_file_handler(options, {kPage, page_headers()});

	std::vector<portus::RouteDef> routes;
	routes.emplace_back("GET", "/meeting/{id}", [page](portus::RequestContext& ctx) {
		return is_uuid(ctx.params.at("id").as_string()) ? page(ctx) : invalid_address();
	});
	routes.emplace_back("GET", "/meeting/{id}/", [](portus::RequestContext& ctx) {
		return redirect_to_meeting(ctx.params.at("id").as_string());
	});
	routes.emplace_back("GET", "/meetings", [page](portus::RequestContext& ctx) {
		const std::optional<std::string> id = queried_meeting(ctx);
		return id ? redirect_to_meeting(*id) : page(ctx);
	});
	routes.emplace_back("GET", "/meetings.html", &redirect_to_canonical);
	routes.emplace_back("GET", "/meetings/", &redirect_to_canonical);
	std::vector<portus::RouteDef> assets = portus::static_file_routes(options);
	routes.insert(routes.end(), std::make_move_iterator(assets.begin()), std::make_move_iterator(assets.end()));
	return routes;
}

}
