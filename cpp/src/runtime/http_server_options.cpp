#include "runtime/http_server_options.hpp"

#include <utility>

#include "runtime/body_limits.hpp"
#include "runtime/fallback_replies.hpp"
#include "runtime/unhandled_error_guard.hpp"

namespace aedilis::runtime {

portus::RouterOptions service_routing() {
	portus::RouterOptions routing;
	routing.strict_paths = true;
	routing.head_uses_get = true;
	return routing;
}

portus::CorsOptions service_cors() {
	portus::CorsOptions cors;
	cors.allow_origin = "*";
	cors.allow_methods = {"GET", "POST", "PATCH", "DELETE", "OPTIONS"};
	return cors;
}

portus::HttpServerOptions service_http_options(std::vector<portus::RouteDef> routes, http::Admission admission,
	portus::Logger http_log, portus::Logger app_log) {
	portus::HttpServerOptions options;
	options.routes = std::move(routes);
	options.admit = std::move(admission);
	options.log = std::move(http_log);
	options.middlewares.push_back(unhandled_error_guard(std::move(app_log)));
	options.routing = service_routing();
	options.cors = service_cors();
	options.not_found = &not_found_reply;
	options.internal_error = &internal_error_reply;
	options.body_too_large = &payload_too_large_reply;
	options.max_body_bytes = kDefaultRouteBodyBytes;
	options.max_route_body_bytes = kServerBodyCapBytes;
	options.worker_threads = kWorkerThreads;
	options.request_timeout_ms = kRequestTimeoutMs;
	options.watch_client_close = true;	// a delegated request of GLab ends with its connection
	return options;
}

}
