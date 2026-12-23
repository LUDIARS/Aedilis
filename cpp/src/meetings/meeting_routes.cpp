#include "meetings/meeting_routes.hpp"

#include <array>

#include "http/node_reply.hpp"
#include "meetings/discord_handlers.hpp"
#include "meetings/glab_handlers.hpp"
#include "meetings/identity_handlers.hpp"
#include "meetings/login_handlers.hpp"
#include "meetings/meeting_answer.hpp"
#include "meetings/meeting_handlers.hpp"
#include "meetings/notice_handlers.hpp"
#include "meetings/public_handlers.hpp"
#include "meetings/response_handlers.hpp"
#include "runtime/body_limits.hpp"

namespace aedilis::meetings {

namespace {

using enum MeetingAccess;

constexpr std::array<MeetingRoute, 24> kRoutes = {{
	{"GET", "/config", Login, &get_public_settings},
	{"GET", "/facilities", Anybody, &get_public_facilities},
	{"POST", "/session", Actor, &post_identity},
	{"POST", "/session/login/start", Login, &post_login_start},
	{"POST", "/session/login/complete", Login, &post_login_completion},
	{"POST", "/session/link", Actor, &post_identity_link},
	{"POST", "/session/logout", Login, &post_logout},
	{"POST", "/session/notifications", Actor, &post_notice_setting, &prepare_notice_setting},
	{"GET", "/session/notifications", Actor, &get_notices},
	{"POST", "/session/notifications/retry", Actor, &post_notice_retry, &prepare_notice_retry},
	{"GET", "/mine", Actor, &get_own_meetings},
	{"GET", "", Actor, &get_meetings},
	{"POST", "", Actor, &post_meeting},
	{"POST", "/{id}/discord-handoff", Anybody, &post_discord_handoff},
	{"DELETE", "/{id}/discord-session", Anybody, &delete_discord_session},
	{"GET", "/{id}", Reader, &get_meeting},
	{"PATCH", "/{id}", Reader, &patch_meeting},
	{"POST", "/{id}/glab-event/finalize", GlabEvent, &post_glab_finalization},
	{"POST", "/{id}/glab-event/cancel", GlabEvent, &post_glab_cancellation},
	{"POST", "/{id}/finalize", Reader, &post_final_date},
	{"DELETE", "/{id}", Reader, &delete_meeting},
	{"POST", "/{id}/responses", Reader, &post_response},
	{"PATCH", "/{id}/responses/{response}", Reader, &patch_response},
	{"DELETE", "/{id}/responses/{response}", Reader, &delete_response},
}};

portus::Reply too_large_reply(const portus::RequestHead&) {
	return http::error_reply(413, "入力が大きすぎます");
}

}

std::span<const MeetingRoute> meeting_route_table() noexcept {
	return kRoutes;
}

std::vector<portus::RouteDef> meeting_routes(const std::shared_ptr<const MeetingServices>& services) {
	std::vector<portus::RouteDef> routes;
	for (const MeetingRoute& route : meeting_route_table()) {
		portus::RouteDef& row = routes.emplace_back(route.method, std::string("/api/meetings") + route.path,
			[services, &route](portus::RequestContext& ctx) {
				return answer_meeting_request(*services, route, ctx, *services->database, {});
			});
		row.with_body_limit(runtime::kMeetingsBodyBytes, &too_large_reply).without_body_merge();
	}
	return routes;
}

}
