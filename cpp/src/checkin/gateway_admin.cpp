#include "checkin/gateway_admin.hpp"

#include <optional>
#include <string>
#include <utility>

#include "checkin/gateway_registry.hpp"
#include "checkin/gateway_token.hpp"
#include "http/node_reply.hpp"
#include "http/request_body.hpp"
#include "portus/crypto.hpp"
#include "portus/util.hpp"

namespace aedilis::checkin {

namespace {

portus::Json gateway_json(const Gateway& gateway) {
	return portus::Json::object({
		{"lan_id", gateway.lan_id},
		{"public_key_pem", gateway.public_key_pem},
		{"facility_id", gateway.facility_id},
		{"label", gateway.label},
		{"created_at", gateway.created_at},
	});
}

portus::Reply register_gateway(persistence::SqlSession& database, const portus::RequestContext& ctx) {
	const std::optional<portus::Json> body = http::truthy_json_body(ctx);
	if (!body) return http::error_reply(400, "bad_json");
	Gateway gateway;
	gateway.lan_id = body->at("lanId").as_string();
	gateway.public_key_pem = body->at("publicKeyPem").as_string();
	gateway.facility_id = body->at("facilityId").as_string();
	if (gateway.lan_id.empty() || gateway.public_key_pem.empty() || gateway.facility_id.empty()) {
		return http::error_reply(400, "bad_request", "lanId/publicKeyPem/facilityId required");
	}
	if (!portus::ed25519_public_from_pem(gateway.public_key_pem)) {
		return http::error_reply(400, "bad_request", "INVALID_PUBLIC_KEY");
	}
	gateway.label = body->at("label").as_string();
	const std::string token = issue_gateway_token();
	gateway.token_hash = hash_gateway_token(token);
	gateway.created_at = portus::now_ms();
	const Gateway stored = save_gateway(database, std::move(gateway));
	return http::json_reply(portus::Json::object({{"gateway", gateway_json(stored)}, {"gatewayToken", token}}));
}

}

auth::AuthenticatedHandler post_gateway(std::shared_ptr<persistence::SqlSession> database) {
	return [database = std::move(database)](portus::RequestContext& ctx, const auth::AuthIdentity&) {
		return register_gateway(*database, ctx);
	};
}

auth::AuthenticatedHandler get_gateways(std::shared_ptr<persistence::SqlSession> database) {
	return [database = std::move(database)](portus::RequestContext&, const auth::AuthIdentity&) {
		portus::Json items = portus::Json::array();
		for (const Gateway& gateway : list_gateways(*database)) items.push_back(gateway_json(gateway));
		return http::json_reply(portus::Json::object({{"items", std::move(items)}}));
	};
}

}
