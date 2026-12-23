#pragma once
// aedilis_meet_oauth: the browser that started on our page is the one that comes back from Google (meet.md §2.2.1,
// §2.4).
#include <optional>
#include <string>
#include <string_view>

#include "portus/http_message.hpp"

namespace aedilis::meet {

// A Set-Cookie header.
using SetCookie = portus::HeaderList::value_type;

[[nodiscard]] SetCookie oauth_cookie(std::string_view state, bool is_https);
[[nodiscard]] SetCookie expired_oauth_cookie(bool is_https);
[[nodiscard]] std::optional<std::string> read_oauth_cookie(const portus::Headers& headers);

}
