#pragma once
// Replies the server sends without a route handler: no route matched, a body over the limit, an uncaught
// error (runtime.md §2.8). They see only the request head and keep no state (Portus calls them from the event
// loop and from workers).
#include <string_view>

#include "portus/http.hpp"
#include "portus/http_message.hpp"

namespace aedilis::runtime {

// True when the path of the request target, before percent-decoding, starts with "/api/" (runtime.md §7.5).
// "/api" itself is not an API path.
[[nodiscard]] bool is_api_path(std::string_view target) noexcept;

// /api/... → 404 application/json {"error":"not_found"} (as Node). Below /api/reservations, /api/meetings
// and /api/meet it must not be cached, like every other answer there. Below /api/integrations/glab it is
// 403 application/json {"error":"unclassified_glab_operation"}.
// Anything else → 404 text/plain "404 Not Found" (Hono's default notFound body). Node redirects these with
// 302 Location: / ; the C++ service keeps Portus' rule that unknown paths are 404 (stage0-portus.md D-3).
[[nodiscard]] portus::Reply not_found_reply(const portus::RequestHead& head);

// 500 text/plain; charset=UTF-8 "Internal Server Error" (Hono's default error handler).
[[nodiscard]] portus::Reply internal_error_reply(const portus::RequestHead& head);

// 413 text/plain; charset=UTF-8 "Payload Too Large" (hono/body-limit's default) for routes without their own
// over-limit reply. Node has no limit on those routes; the C++ service caps them (README "Node との差分").
[[nodiscard]] portus::Reply payload_too_large_reply(const portus::RequestHead& head);

}
