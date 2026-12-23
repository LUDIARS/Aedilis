#include "runtime/health_body.hpp"

namespace aedilis::runtime {

portus::Json health_ok_body(const HealthFacts& facts) {
	const portus::Json gateway = facts.default_gateway_url ? portus::Json(*facts.default_gateway_url) : portus::Json(nullptr);
	return portus::Json::object({
		{"ok", true},
		{"service", kServiceName},
		{"version", facts.version},
		{"port", facts.port},
		{"databaseBackend", kDatabaseBackend},
		{"defaultGatewayUrl", gateway},
	});
}

portus::Json health_unavailable_body(std::string_view version) {
	return portus::Json::object({
		{"ok", false},
		{"service", kServiceName},
		{"version", version},
		{"databaseBackend", kDatabaseBackend},
	});
}

}
