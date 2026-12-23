#pragma once
// The outbound HTTP seam: portus::fetch in the service, a function in the tests.
#include <functional>
#include <string>

#include "portus/net.hpp"

namespace aedilis::http {

// Blocks until the exchange ends, so call it from a worker thread. Throws what portus::fetch throws.
using HttpCall = std::function<portus::FetchResponse(const std::string& url, const portus::FetchRequest& request)>;

}
