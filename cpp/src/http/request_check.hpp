#pragma once
// Whether a request may still be served (assertActive in Node's routers).
#include <functional>

#include "portus/http.hpp"

namespace aedilis::http {

// Throws when it may not: a GLab delegation expires and ends with its connection. Handlers call it right before they
// change something and before they answer.
using RequestCheck = std::function<void(const portus::RequestContext&)>;

// For requests that were authenticated directly.
inline void always_active(const portus::RequestContext&) {}

}
