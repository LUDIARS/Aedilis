#pragma once
// The two bodies of GET /api/health (runtime.md §2.4). Key order is fixed.
#include <optional>
#include <string>
#include <string_view>

#include "portus/json.hpp"

namespace aedilis::runtime {

inline constexpr std::string_view kServiceName = "aedilis";
// The C++ service is PostgreSQL only.
inline constexpr std::string_view kDatabaseBackend = "postgres";

struct HealthFacts {
	std::string version;							// the corpus manifest version
	int port = 0;									// the configured AEDILIS_PORT value, not the bound port
	std::optional<std::string> default_gateway_url;	// null when unset
};

// 200: {"ok":true,"service":"aedilis","version":…,"port":…,"databaseBackend":"postgres","defaultGatewayUrl":…|null}
[[nodiscard]] portus::Json health_ok_body(const HealthFacts& facts);

// 503: {"ok":false,"service":"aedilis","version":…,"databaseBackend":"postgres"} (no port, no gateway URL)
[[nodiscard]] portus::Json health_unavailable_body(std::string_view version);

}
