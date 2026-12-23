#include "meet/oauth_cookie.hpp"

#include "meet/oauth_state_store.hpp"
#include "portus/http_cookie.hpp"

namespace aedilis::meet {

namespace {

constexpr const char* kSetCookie = "Set-Cookie";
constexpr std::string_view kCookie = "aedilis_meet_oauth";

portus::SetCookieOptions cookie_options(bool is_https) {
	portus::SetCookieOptions options;
	options.path = "/api/meet/oauth";
	options.http_only = true;
	options.secure = is_https;
	options.same_site = portus::CookieSameSite::lax;	// Google sends the browser back from its own site
	return options;
}

}

SetCookie oauth_cookie(std::string_view state, bool is_https) {
	portus::SetCookieOptions options = cookie_options(is_https);
	options.max_age = kOAuthStateMs / 1000;
	return {kSetCookie, portus::set_cookie_header(kCookie, state, options)};
}

SetCookie expired_oauth_cookie(bool is_https) {
	return {kSetCookie, portus::delete_cookie_header(kCookie, cookie_options(is_https))};
}

std::optional<std::string> read_oauth_cookie(const portus::Headers& headers) {
	return portus::get_cookie(headers, kCookie);
}

}
