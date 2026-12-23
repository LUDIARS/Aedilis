#pragma once
// The gateway_registry table: which gateways may vouch for people, and where (checkin.md §3).
// Every function throws persistence::DatabaseError.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "persistence/sql_session.hpp"

namespace aedilis::checkin {

struct Gateway {
	std::string lan_id;
	std::string public_key_pem;	// as registered; Node also accepted certificates and private keys
	std::string facility_id;	// the only facility it may vouch for
	std::string label;
	std::string token_hash;		// "" for a gateway registered before there were tokens
	std::int64_t created_at = 0;

	[[nodiscard]] bool operator==(const Gateway&) const = default;
};

[[nodiscard]] std::optional<Gateway> find_gateway(persistence::SqlSession& session, std::string_view lan_id);
[[nodiscard]] std::optional<Gateway> find_gateway_by_token_hash(persistence::SqlSession& session,
	std::string_view token_hash);

// The oldest first.
[[nodiscard]] std::vector<Gateway> list_gateways(persistence::SqlSession& session);

// Add the gateway, or replace everything but created_at of the one with the same lan_id. Returns what is stored.
[[nodiscard]] Gateway save_gateway(persistence::SqlSession& session, Gateway gateway);

}
