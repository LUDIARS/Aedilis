#include "checkin/checkin_routes.hpp"

#include <utility>

#include "auth/authenticated_route.hpp"
#include "checkin/attendance_lists.hpp"
#include "checkin/checkin_handlers.hpp"
#include "checkin/gateway_admin.hpp"
#include "checkin/gps_admission.hpp"
#include "checkin/gps_refusal.hpp"
#include "http/node_reply.hpp"
#include "runtime/body_limits.hpp"

namespace aedilis::checkin {

namespace {

constexpr const char* kGateways = "/api/admin/gateways";

portus::Reply too_large_reply(const portus::RequestHead&) {
	return http::error_reply(413, "payload_too_large");
}

portus::Reply photo_too_large_reply(const portus::RequestHead&) {
	return http::error_reply(413, to_text(GpsRefusal::PhotoInvalid));
}

portus::RouteDef post_json(const char* path, portus::Handler handler) {
	portus::RouteDef route("POST", path, std::move(handler));
	route.with_body_limit(runtime::kCheckinJsonBodyBytes, &too_large_reply);
	return route;
}

}

std::vector<portus::RouteDef> checkin_routes(const CheckinServices& services,
	const std::shared_ptr<const auth::TokenVerifier>& tokens) {
	const auto for_login = [&tokens](auth::AuthenticatedHandler handler) {
		return auth::require_auth(tokens, std::move(handler));
	};
	const auto for_admin = [&for_login](auth::AuthenticatedHandler handler) {
		return for_login(auth::require_admin(std::move(handler)));
	};
	const auto for_gateway = [&services](GatewayHandler handler) {
		return require_gateway(services.database, std::move(handler));
	};
	std::vector<portus::RouteDef> routes;
	routes.push_back(post_json("/api/checkin/verify", for_login(post_attestation(services))));
	routes.emplace_back("POST", kGpsCheckinPath, for_login(post_gps_checkin(services)));
	routes.back().with_body_limit(runtime::kGpsPhotoBodyBytes, &photo_too_large_reply).without_body_merge();
	routes.push_back(post_json("/api/checkin/gateway-verify", for_gateway(post_gateway_attestation(services))));
	routes.push_back(post_json("/api/checkin/events-summary", for_gateway(post_event_counts(services.database))));
	routes.emplace_back("GET", "/api/checkin/mine", for_login(list_own_attendance(services.database)));
	routes.emplace_back("GET", "/api/checkin", for_admin(list_all_attendance(services)));
	routes.push_back(post_json(kGateways, for_admin(post_gateway(services.database))));
	routes.emplace_back("GET", kGateways, for_admin(get_gateways(services.database)));
	return routes;
}

}
