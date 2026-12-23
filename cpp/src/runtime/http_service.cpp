#include "runtime/http_service.hpp"

#include <stdexcept>
#include <utility>

#include "portus/event_loop.hpp"
#include "portus/stop_signal.hpp"
#include "runtime/drain_timeout.hpp"

namespace aedilis::runtime {

int listen_on_all_interfaces(portus::HttpServer& server, int port) {
	try {
		return server.listen(port, "::");
	} catch (const std::runtime_error&) {
		// A host without IPv6, or a port in use. The second attempt reports the latter.
		return server.listen(port, "0.0.0.0");
	}
}

void serve_until_stopped(portus::HttpServerOptions options, int port, const std::function<void(int)>& on_listening) {
	portus::EventLoop loop;
	portus::HttpServer server(loop, std::move(options));
	// Declared after the server so it is destroyed first: on Windows the console handler is held until the
	// stop procedure below has finished.
	const portus::StopSignal stop(loop, [&loop, &server](portus::StopReason reason) {
		server.drain(drain_timeout_ms(reason), [&loop] { loop.stop(); });
	});
	on_listening(listen_on_all_interfaces(server, port));
	loop.run();
	server.close();
}

}
