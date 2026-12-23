#include "reservation/reservation_routes.hpp"

#include <utility>

#include "auth/authenticated_route.hpp"
#include "http/node_reply.hpp"
#include "reservation/reservation_guard.hpp"
#include "reservation/reservation_reads.hpp"
#include "reservation/reservation_writes.hpp"
#include "runtime/body_limits.hpp"

namespace aedilis::reservation {

namespace {

constexpr const char* kCollection = "/api/reservations";
constexpr const char* kOne = "/api/reservations/{id}";

portus::Reply too_large_reply(const portus::RequestHead&) {
	return http::text_reply("Payload Too Large", 413, {{"Cache-Control", "private, no-store"}});
}

}

std::vector<portus::RouteDef> reservation_routes(const ReservationServices& services,
	const std::shared_ptr<const auth::TokenVerifier>& tokens) {
	const auto for_login = [&tokens](auth::AuthenticatedHandler handler) {
		return guard_reservations(auth::require_auth(tokens, std::move(handler)));
	};
	std::vector<portus::RouteDef> routes;
	routes.emplace_back("GET", "/api/reservations/capabilities", for_login(&reservation_capabilities));
	routes.emplace_back("GET", "/api/reservations/public", guard_reservations(list_public_reservations(services)));
	routes.emplace_back("GET", kCollection, for_login(list_visible_reservations(services)));
	routes.emplace_back("GET", "/api/reservations/mine", for_login(list_own_reservations(services)));
	routes.emplace_back("POST", kCollection, for_login(post_reservation(services)));
	routes.back().with_body_limit(runtime::kReservationBodyBytes, &too_large_reply);
	routes.emplace_back("PATCH", kOne, for_login(patch_reservation(services)));
	routes.back().with_body_limit(runtime::kReservationBodyBytes, &too_large_reply);
	routes.emplace_back("DELETE", kOne, for_login(delete_reservation(services)));
	return routes;
}

}
