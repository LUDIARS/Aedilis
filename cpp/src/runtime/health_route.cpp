#include "runtime/health_route.hpp"

#include <utility>

#include "http/node_reply.hpp"
#include "runtime/database_probe.hpp"

namespace aedilis::runtime {

portus::RouteDef health_route(HealthFacts facts, std::shared_ptr<persistence::SqlSession> database) {
	auto handler = [facts = std::move(facts), database = std::move(database)](portus::RequestContext&) -> portus::Reply {
		if (!database_reachable(*database)) return http::json_reply(health_unavailable_body(facts.version), 503);
		return http::json_reply(health_ok_body(facts));
	};
	return portus::RouteDef("GET", kHealthPath, std::move(handler), portus::Json::object(), "runtime health");
}

}
