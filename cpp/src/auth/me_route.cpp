#include "auth/me_route.hpp"

#include <utility>

#include "auth/authenticated_route.hpp"
#include "http/node_reply.hpp"
#include "persistence/user_display_cache.hpp"
#include "portus/util.hpp"

namespace aedilis::auth {

namespace {

portus::Json me_body(const AuthIdentity& caller) {
	return portus::Json::object({
		{"userId", caller.user_id},
		{"displayName", caller.display_name ? portus::Json(*caller.display_name) : portus::Json()},
		{"role", caller.role},
		{"isAdmin", caller.is_admin},
	});
}

}

portus::RouteDef me_route(std::shared_ptr<const TokenVerifier> verifier,
	std::shared_ptr<persistence::SqlSession> database) {
	AuthenticatedHandler handler = [database = std::move(database)](portus::RequestContext&,
		const AuthIdentity& caller) -> portus::Reply {
		if (caller.display_name && !caller.display_name->empty()) {
			persistence::upsert_user_display(*database, caller.user_id, *caller.display_name, portus::now_ms());
		}
		return http::json_reply(me_body(caller));
	};
	return portus::RouteDef("GET", kMePath, require_auth(std::move(verifier), std::move(handler)),
		portus::Json::object(), "the caller's identity");
}

}
