#pragma once
// Settings that name another service by its origin, and nothing more: scheme, host and port.
#include <optional>
#include <string_view>

#include "portus/url.hpp"

namespace aedilis::runtime {

// text as a URL without user, path, query and fragment; one trailing slash is allowed. nullopt for anything else.
[[nodiscard]] std::optional<portus::Url> parse_service_origin(std::string_view text);

// localhost, 127.0.0.1 or [::1]: only there may a service be called without TLS.
[[nodiscard]] bool is_loopback(const portus::Url& url) noexcept;

}
