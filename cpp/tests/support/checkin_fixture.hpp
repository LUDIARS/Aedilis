#pragma once
// The check-in over in-memory tables with one registered gateway, "lan-1" at "room-101".
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "checkin/checkin_services.hpp"
#include "checkin/gateway_token.hpp"
#include "support/checkin_tables.hpp"
#include "support/gateway_signer.hpp"
#include "support/memory_log_sink.hpp"

namespace aedilis::testing {

inline constexpr std::string_view kGatewayToken = "gateway_route_test_token_12345678901234567890";

class CheckinFixture {
public:
	CheckinFixture() {
		tables->rows.gateways.push_back({.lan_id = "lan-1", .public_key_pem = gateway.public_key_pem(),
			.facility_id = "room-101", .label = "Room 101", .token_hash = checkin::hash_gateway_token(kGatewayToken),
			.created_at = 1});
		services.database = tables;
		services.notify = [this](const checkin::AttendanceEvent& event) { events.push_back(event); };
		services.ask_cernere = [](std::string_view, std::string_view, const portus::Json&) -> portus::Json {
			throw cernere::ProjectRequestError("not connected");
		};
		services.log = portus::Logger("app", portus::LogLevel::Info, {log});
	}
	CheckinFixture(const CheckinFixture&) = delete;	// the notifier refers to this object
	CheckinFixture& operator=(const CheckinFixture&) = delete;

	// A confirmed reservation of room-101 by alice.
	void reserve(std::string id, reservation::TimeSpan time) {
		reservation::Reservation booking;
		booking.id = std::move(id);
		booking.facility_id = "room-101";
		booking.owner_user_id = "user-alice";
		booking.time = time;
		booking.state = std::string(reservation::kConfirmed);
		tables->rows.reservations.push_back(std::move(booking));
	}

	GatewaySigner gateway;
	std::shared_ptr<CheckinTables> tables = std::make_shared<CheckinTables>();
	std::shared_ptr<MemoryLogSink> log = std::make_shared<MemoryLogSink>();
	std::vector<checkin::AttendanceEvent> events;	// what was announced
	checkin::CheckinServices services;
};

// What the gateway says when it recognised alice at the time.
inline portus::Json attestation_claims(std::int64_t issued_at, std::string_view nonce = "nonce-1") {
	return portus::Json::object({{"sub", "user-alice"}, {"placeId", "room-101"}, {"lanId", "lan-1"}, {"nonce", nonce},
		{"issuedAt", issued_at}});
}

}
