#pragma once
// Checks that a request passes before its body is received (HttpServerOptions::admit), so that a refused one does
// not cost the memory for its body.
#include <functional>
#include <optional>

#include "portus/http.hpp"

namespace aedilis::http {

// A reply refuses the request; nullopt lets it go on to its handler. The check sees the route and the headers of every
// matched request, also of routes that it does not care about. It runs on the event loop: it must not block.
using Admission = std::function<std::optional<portus::Reply>(portus::RequestContext& ctx)>;

}
