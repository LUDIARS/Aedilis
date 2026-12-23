#pragma once
// The cookies of the meeting pages (meetings-session.md §2.4). The functions that build one return a Set-Cookie header.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "portus/http_message.hpp"

namespace aedilis::meetings {

using SetCookie = portus::HeaderList::value_type;

inline constexpr std::string_view kSessionCookie = "__Host-aedilis_meeting_session";
inline constexpr std::string_view kLoginNonceCookie = "__Host-aedilis_login_nonce";
inline constexpr std::string_view kDeviceCookie = "aedilis_meeting_device";
inline constexpr std::string_view kDiscordCookie = "aedilis_discord_respondent";

inline constexpr std::int64_t kLoginNonceSeconds = 300;
inline constexpr std::int64_t kDeviceSeconds = 180LL * 24 * 60 * 60;
inline constexpr std::int64_t kDiscordDeviceSeconds = 12LL * 60 * 60;

// The value the browser sent, or nullopt when there is none or it is empty.
[[nodiscard]] std::optional<std::string> read_cookie(const portus::Headers& headers, std::string_view name);

// For the whole site, only over HTTPS and only from the site itself.
[[nodiscard]] SetCookie session_cookie(std::string_view session_id, std::int64_t max_age_seconds);
[[nodiscard]] SetCookie expired_session_cookie();
[[nodiscard]] SetCookie login_nonce_cookie(std::string_view nonce);
[[nodiscard]] SetCookie expired_login_nonce_cookie();

// For /api/meetings. is_https adds Secure: without HTTPS a browser would drop the cookie.
[[nodiscard]] SetCookie device_cookie(std::string_view value, bool is_https);
[[nodiscard]] SetCookie expired_device_cookie(bool is_https);

// For one meeting. Throws std::invalid_argument for an ID that cannot stand in a cookie's path.
[[nodiscard]] SetCookie discord_cookie(std::string_view value, std::string_view meeting_id, bool is_https);
[[nodiscard]] SetCookie expired_discord_cookie(std::string_view meeting_id, bool is_https);

}
