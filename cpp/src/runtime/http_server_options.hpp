#pragma once
// The HTTP behaviour shared by every route (runtime.md §2.2–§2.3, §2.8–§2.9).
#include <cstddef>
#include <vector>

#include "http/admission.hpp"
#include "portus/http.hpp"
#include "portus/log.hpp"

namespace aedilis::runtime {

// Hono matches paths strictly (/a, /a/ and //a differ) and answers HEAD with the GET route.
[[nodiscard]] portus::RouterOptions service_routing();

// cors({ origin: '*', allowMethods: ['GET','POST','PATCH','DELETE','OPTIONS'] }): every reply carries
// Access-Control-Allow-Origin: *; OPTIONS on a path in the route table is 204 with the methods and the
// trimmed Access-Control-Request-Headers. OPTIONS on a path outside the table is 404 (D-3).
[[nodiscard]] portus::CorsOptions service_cors();

// Request timing. Node's own request timeout is 300 s; a GPS photo upload (10 MiB) over a slow mobile
// uplink needs more than Portus' 30 s default.
inline constexpr int kRequestTimeoutMs = 120000;
inline constexpr std::size_t kWorkerThreads = 4;

// Everything above plus the fallback replies, the body limits and the unhandled-error guard. admission runs before
// the body of a matched request is received.
// http_log receives Portus' own records (keep its threshold at warn: Node writes no access log);
// app_log receives the guard's records.
[[nodiscard]] portus::HttpServerOptions service_http_options(std::vector<portus::RouteDef> routes,
	http::Admission admission, portus::Logger http_log, portus::Logger app_log);

}
