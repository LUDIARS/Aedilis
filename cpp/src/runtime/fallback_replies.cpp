#include "runtime/fallback_replies.hpp"

#include "http/node_reply.hpp"

namespace aedilis::runtime {

namespace {

constexpr std::string_view kApiPrefix = "/api/";

constexpr std::string_view kReservationsPath = "/api/reservations";

std::string_view path_of(std::string_view target) {
	const std::size_t query = target.find('?');
	return query == std::string_view::npos ? target : target.substr(0, query);
}

bool is_reservation_path(std::string_view target) {
	const std::string_view path = path_of(target);
	if (!path.starts_with(kReservationsPath)) return false;
	return path.size() == kReservationsPath.size() || path[kReservationsPath.size()] == '/';
}

}

bool is_api_path(std::string_view target) noexcept {
	return path_of(target).starts_with(kApiPrefix);
}

portus::Reply not_found_reply(const portus::RequestHead& head) {
	if (!is_api_path(head.target)) return http::text_reply("404 Not Found", 404);
	portus::Reply reply = http::error_reply(404, "not_found");
	if (is_reservation_path(head.target)) reply.headers.emplace_back("Cache-Control", "private, no-store");
	return reply;
}

portus::Reply internal_error_reply(const portus::RequestHead&) {
	return http::text_reply("Internal Server Error", 500);
}

portus::Reply payload_too_large_reply(const portus::RequestHead&) {
	return http::text_reply("Payload Too Large", 413);
}

}
