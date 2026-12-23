#include "checkin/gateway_registry.hpp"

#include <utility>

namespace aedilis::checkin {

namespace {

constexpr std::string_view kSelectGateway =
	"SELECT lan_id, public_key_pem, facility_id, label, token_hash, created_at FROM gateway_registry ";

Gateway read_row(const persistence::Row& row) {
	return {
		.lan_id = row.text("lan_id"),
		.public_key_pem = row.text("public_key_pem"),
		.facility_id = row.text("facility_id"),
		.label = row.text("label"),
		.token_hash = row.text("token_hash"),
		.created_at = row.integer("created_at"),
	};
}

std::optional<Gateway> find_where(persistence::SqlSession& session, std::string_view condition,
	std::string_view value) {
	const std::optional<persistence::Row> row = session.get(std::string(kSelectGateway).append(condition), {value});
	if (!row) return std::nullopt;
	return read_row(*row);
}

}

std::optional<Gateway> find_gateway(persistence::SqlSession& session, std::string_view lan_id) {
	return find_where(session, "WHERE lan_id = ?", lan_id);
}

std::optional<Gateway> find_gateway_by_token_hash(persistence::SqlSession& session, std::string_view token_hash) {
	return find_where(session, "WHERE token_hash = ?", token_hash);
}

std::vector<Gateway> list_gateways(persistence::SqlSession& session) {
	std::vector<Gateway> gateways;
	for (const persistence::Row& row : session.all(std::string(kSelectGateway).append("ORDER BY created_at"))) {
		gateways.push_back(read_row(row));
	}
	return gateways;
}

Gateway save_gateway(persistence::SqlSession& session, Gateway gateway) {
	gateway.created_at = session.transact([&](persistence::SqlSession& transaction) {
		transaction.run(
			"INSERT INTO gateway_registry (lan_id, public_key_pem, facility_id, label, token_hash, created_at) "
			"VALUES (?, ?, ?, ?, ?, ?) ON CONFLICT(lan_id) DO UPDATE SET public_key_pem = excluded.public_key_pem, "
			"facility_id = excluded.facility_id, label = excluded.label, token_hash = excluded.token_hash",
			{gateway.lan_id, gateway.public_key_pem, gateway.facility_id, gateway.label, gateway.token_hash,
				gateway.created_at});
		// An older registration keeps its time.
		return find_gateway(transaction, gateway.lan_id).value().created_at;
	});
	return gateway;
}

}
