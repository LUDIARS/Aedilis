#include "meet/meet_routes.hpp"

#include <array>
#include <string>

#include "http/node_reply.hpp"
#include "meet/meet_answer.hpp"
#include "meet/oauth_handlers.hpp"
#include "meet/space_handlers.hpp"
#include "runtime/body_limits.hpp"

namespace aedilis::meet {

namespace {

struct MeetRoute {
	const char* method;
	const char* path;	// after "/api/meet"
	MeetHandler handler;
};

constexpr std::array<MeetRoute, 8> kRoutes = {{
	{"GET", "/status", &get_status},
	{"POST", "/oauth/start", &post_oauth_start},
	{"POST", "/oauth/complete", &post_oauth_completion},
	{"GET", "/oauth/callback", &get_oauth_callback},
	{"GET", "/external/{kind}/{id}", &get_event_space},
	{"POST", "/external/{kind}/{id}", &post_event_space},
	{"GET", "/{id}", &get_meeting_space},
	{"POST", "/{id}", &post_meeting_space},
}};

// Node's limit throws an error that the router does not know.
portus::Reply too_large_reply(const portus::RequestHead&) {
	return http::error_reply(503, kMeetFailure);
}

}

std::vector<portus::RouteDef> meet_routes(const std::shared_ptr<const MeetServices>& services) {
	std::vector<portus::RouteDef> routes;
	for (const MeetRoute& route : kRoutes) {
		portus::RouteDef& row = routes.emplace_back(route.method, std::string("/api/meet") + route.path,
			[services, handler = route.handler](portus::RequestContext& ctx) {
				return answer_meet_request(*services, handler, ctx);
			});
		row.with_body_limit(runtime::kManagedMeetBodyBytes, &too_large_reply).without_body_merge();
	}
	return routes;
}

}
