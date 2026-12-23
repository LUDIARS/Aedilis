#include "runtime/fallback_replies.hpp"

#include "glab/glab_operation.hpp"
#include "glab/glab_replies.hpp"
#include "http/node_reply.hpp"

namespace aedilis::runtime {

namespace {

constexpr std::string_view kApiPrefix = "/api/";

constexpr std::string_view kReservationsPath = "/api/reservations";
constexpr std::string_view kMeetingsPath = "/api/meetings";
constexpr std::string_view kMeetPath = "/api/meet";

std::string_view path_of(std::string_view target) {
	const std::size_t query = target.find('?');
	return query == std::string_view::npos ? target : target.substr(0, query);
}

// Whether the target is the area or something below it.
bool is_in_area(std::string_view target, std::string_view area) {
	const std::string_view path = path_of(target);
	return path.starts_with(area) && (path.size() == area.size() || path[area.size()] == '/');
}

}

bool is_api_path(std::string_view target) noexcept {
	return path_of(target).starts_with(kApiPrefix);
}

portus::Reply not_found_reply(const portus::RequestHead& head) {
	if (!is_api_path(head.target)) return http::text_reply("404 Not Found", 404);
	if (is_in_area(head.target, glab::kGlabPath)) return glab::unclassified_reply();
	portus::Reply reply = http::error_reply(404, "not_found");
	if (is_in_area(head.target, kReservationsPath)) reply.headers.emplace_back("Cache-Control", "private, no-store");
	if (is_in_area(head.target, kMeetingsPath) || is_in_area(head.target, kMeetPath)) {
		reply.headers.emplace_back("Cache-Control", "no-store");
	}
	return reply;
}

portus::Reply internal_error_reply(const portus::RequestHead&) {
	return http::text_reply("Internal Server Error", 500);
}

portus::Reply payload_too_large_reply(const portus::RequestHead&) {
	return http::text_reply("Payload Too Large", 413);
}

}
