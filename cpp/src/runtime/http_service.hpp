#pragma once
// Runs the HTTP server on the calling thread until a stop signal (runtime.md §2.9–§2.10).
#include <functional>

#include "portus/http.hpp"

namespace aedilis::runtime {

// Listen on every interface: "::" with IPv4 (dual stack), or "0.0.0.0" where IPv6 cannot be bound, as Node does.
// Returns the bound port. Throws std::runtime_error naming the address when neither can be bound.
int listen_on_all_interfaces(portus::HttpServer& server, int port);

// Listen, call on_listening(bound port) on this thread, and serve until SIGINT, SIGTERM or a Windows console
// event. Then stop accepting, let requests in progress finish within drain_timeout_ms, and return after the
// workers have joined. A second signal of the same kind ends the process at once.
// Only one call may be active in a process (portus::StopSignal).
void serve_until_stopped(portus::HttpServerOptions options, int port, const std::function<void(int)>& on_listening);

}
