#include "facility/facility_routes.hpp"

#include <optional>
#include <string>
#include <utility>

#include "facility/facility_cache.hpp"
#include "facility/facility_json.hpp"
#include "http/node_reply.hpp"
#include "http/request_body.hpp"
#include "portus/util.hpp"

namespace aedilis::facility {

namespace {

// The facility as it is now, with the overlap flag that counts.
portus::Json synced_view(const FacilityServices& services, const Facility& facility) {
	const bool allows_overlap =
		sync_facility_cache(*services.database, services.source->source_name(), facility, portus::now_ms());
	return facility_json(facility, allows_overlap);
}

std::optional<Facility> requested_facility(const FacilityServices& services, const portus::RequestContext& ctx) {
	return services.source->find(ctx.params.at("id").as_string());
}

portus::Reply facility_reply(portus::Json view) {
	return http::json_reply(portus::Json::object({{"facility", std::move(view)}}));
}

}

auth::AuthenticatedHandler list_facilities(FacilityServices services) {
	return [services = std::move(services)](portus::RequestContext& ctx, const auth::AuthIdentity&) -> portus::Reply {
		portus::Json items = portus::Json::array();
		for (const Facility& facility : services.source->list()) {
			services.assert_active(ctx);
			items.push_back(synced_view(services, facility));
		}
		services.assert_active(ctx);
		return http::json_reply(portus::Json::object({{"items", std::move(items)}}));
	};
}

auth::AuthenticatedHandler get_facility(FacilityServices services) {
	return [services = std::move(services)](portus::RequestContext& ctx, const auth::AuthIdentity&) -> portus::Reply {
		const std::optional<Facility> facility = requested_facility(services, ctx);
		if (!facility) return http::error_reply(404, "facility_not_found");
		services.assert_active(ctx);
		portus::Json view = synced_view(services, *facility);
		services.assert_active(ctx);
		return facility_reply(std::move(view));
	};
}

auth::AuthenticatedHandler change_facility_overlap(FacilityServices services) {
	return [services = std::move(services)](portus::RequestContext& ctx, const auth::AuthIdentity&) -> portus::Reply {
		const std::optional<Facility> facility = requested_facility(services, ctx);
		if (!facility) return http::error_reply(404, "facility_not_found");
		const std::optional<portus::Json> body = http::truthy_json_body(ctx);
		if (!body || !body->at("allowOverlap").is_bool()) {
			return http::error_reply(400, "bad_request", "allowOverlap required");
		}
		static_cast<void>(synced_view(services, *facility));	// the row must exist before it can be changed
		set_facility_overlap(*services.database, facility->id, body->at("allowOverlap").as_bool());
		return facility_reply(synced_view(services, *facility));
	};
}

std::vector<portus::RouteDef> facility_routes(const FacilityServices& services,
	const std::shared_ptr<const auth::TokenVerifier>& tokens) {
	std::vector<portus::RouteDef> routes;
	routes.emplace_back("GET", "/api/facilities", auth::require_auth(tokens, list_facilities(services)));
	routes.emplace_back("GET", "/api/facilities/{id}", auth::require_auth(tokens, get_facility(services)));
	routes.emplace_back("POST", "/api/facilities/{id}/overlap",
		auth::require_auth(tokens, auth::require_admin(change_facility_overlap(services))));
	return routes;
}

}
