#include "meetings/meeting_cookies.hpp"

#include "portus/http_cookie.hpp"

namespace aedilis::meetings {

namespace {

constexpr const char* kSetCookie = "Set-Cookie";
constexpr std::string_view kMeetingsPath = "/api/meetings";

portus::SetCookieOptions site_options() {
	portus::SetCookieOptions options;
	options.http_only = true;
	options.secure = true;
	options.same_site = portus::CookieSameSite::strict;
	return options;
}

portus::SetCookieOptions device_options(std::string path, bool is_https) {
	portus::SetCookieOptions options;
	options.path = std::move(path);
	options.http_only = true;
	options.secure = is_https;
	options.same_site = portus::CookieSameSite::lax;
	return options;
}

std::string meeting_path(std::string_view meeting_id) {
	return std::string(kMeetingsPath).append("/").append(meeting_id);
}

SetCookie set(std::string_view name, std::string_view value, std::int64_t max_age, portus::SetCookieOptions options) {
	options.max_age = max_age;
	return {kSetCookie, portus::set_cookie_header(name, value, options)};
}

SetCookie expire(std::string_view name, const portus::SetCookieOptions& options) {
	return {kSetCookie, portus::delete_cookie_header(name, options)};
}

}

std::optional<std::string> read_cookie(const portus::Headers& headers, std::string_view name) {
	std::optional<std::string> value = portus::get_cookie(headers, name);
	if (value && value->empty()) return std::nullopt;
	return value;
}

SetCookie session_cookie(std::string_view session_id, std::int64_t max_age_seconds) {
	return set(kSessionCookie, session_id, max_age_seconds, site_options());
}

SetCookie expired_session_cookie() {
	return expire(kSessionCookie, site_options());
}

SetCookie login_nonce_cookie(std::string_view nonce) {
	return set(kLoginNonceCookie, nonce, kLoginNonceSeconds, site_options());
}

SetCookie expired_login_nonce_cookie() {
	return expire(kLoginNonceCookie, site_options());
}

SetCookie device_cookie(std::string_view value, bool is_https) {
	return set(kDeviceCookie, value, kDeviceSeconds, device_options(std::string(kMeetingsPath), is_https));
}

SetCookie expired_device_cookie(bool is_https) {
	return expire(kDeviceCookie, device_options(std::string(kMeetingsPath), is_https));
}

SetCookie discord_cookie(std::string_view value, std::string_view meeting_id, bool is_https) {
	return set(kDiscordCookie, value, kDiscordDeviceSeconds, device_options(meeting_path(meeting_id), is_https));
}

SetCookie expired_discord_cookie(std::string_view meeting_id, bool is_https) {
	return expire(kDiscordCookie, device_options(meeting_path(meeting_id), is_https));
}

}
