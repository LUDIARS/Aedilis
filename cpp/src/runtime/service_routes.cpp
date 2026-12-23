#include "runtime/service_routes.hpp"

#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "auth/me_route.hpp"
#include "checkin/checkin_routes.hpp"
#include "checkin/gps_admission.hpp"
#include "facility/facility_routes.hpp"
#include "glab/glab_routes.hpp"
#include "glab/request_gate.hpp"
#include "identity/corpus_manifest.hpp"
#include "meet/meet_routes.hpp"
#include "meetings/meeting_pages.hpp"
#include "meetings/meeting_routes.hpp"
#include "reservation/reservation_routes.hpp"
#include "runtime/health_body.hpp"
#include "runtime/health_route.hpp"
#include "runtime/local_time.hpp"
#include "runtime/public_assets.hpp"

namespace aedilis::runtime {

namespace {

void append(std::vector<portus::RouteDef>& routes, std::vector<portus::RouteDef> more) {
	routes.insert(routes.end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
}

}

std::vector<portus::RouteDef> service_routes(const ServiceSettings& settings, const RouteServices& services,
	const std::filesystem::path& public_root) {
	HealthFacts facts;
	facts.version = std::string(identity::corpus_manifest_version());
	facts.port = settings.port;
	facts.default_gateway_url = settings.default_gateway_url;

	std::vector<portus::RouteDef> routes;
	routes.push_back(health_route(std::move(facts), services.database));
	routes.push_back(identity::corpus_manifest_route());
	routes.push_back(auth::me_route(services.tokens, services.database));
	append(routes, meetings::meeting_routes(services.meetings));
	append(routes, meet::meet_routes(services.meet));
	const facility::FacilityServices facilities{.database = services.database, .source = services.facilities};
	append(routes, facility::facility_routes(facilities, services.tokens));
	const reservation::ReservationServices reservations{.database = services.database,
		.facilities = services.facilities, .context_secret = services.booking_context_secret,
		.local_to_utc = &local_time_to_utc};
	append(routes, reservation::reservation_routes(reservations, services.tokens));
	append(routes, checkin::checkin_routes({.database = services.database, .notify = services.notify_attendance,
		.ask_cernere = services.ask_cernere, .policy = settings.checkin_policy, .local_to_utc = &local_time_to_utc,
		.log = services.log}, services.tokens));
	append(routes, glab::glab_routes(std::make_shared<const glab::GlabServices>(glab::GlabServices{
		.delegations = cernere::CompositeDelegations(services.ask_authority),
		.admin_ids = settings.admin_ids,
		.facilities = facilities,
		.reservations = reservations,
		.meetings = services.meetings,
		.meet = services.meet,
		.log = services.log,
	})));
	append(routes, meetings::meeting_page_routes(public_root));
	append(routes, public_asset_routes(public_root));
	return routes;
}

http::Admission service_admission(const RouteServices& services) {
	return [admit_photo = checkin::gps_admission(services.tokens), admit_glab = glab::glab_admission()](
		portus::RequestContext& ctx) {
		std::optional<portus::Reply> refusal = admit_photo(ctx);
		return refusal ? std::move(refusal) : admit_glab(ctx);
	};
}

}
