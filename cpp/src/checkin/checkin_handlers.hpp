#pragma once
// The handlers that record something at a facility (checkin.md §2.2–§2.5).
#include <memory>

#include "auth/authenticated_route.hpp"
#include "checkin/checkin_services.hpp"
#include "checkin/gateway_auth.hpp"
#include "persistence/sql_session.hpp"

namespace aedilis::checkin {

// POST /api/checkin/verify: the attestation a person got from the gateway for themselves.
[[nodiscard]] auth::AuthenticatedHandler post_attestation(CheckinServices services);

// POST /api/checkin/gps: the form of gps_input.hpp. The limit on attempts is in gps_admission.hpp.
[[nodiscard]] auth::AuthenticatedHandler post_gps_checkin(CheckinServices services);

// POST /api/checkin/gateway-verify: an attestation the gateway sends itself, for a person without a browser.
[[nodiscard]] GatewayHandler post_gateway_attestation(CheckinServices services);

// POST /api/checkin/events-summary: {"counts":{…}} of event_counts.hpp. Sending it again stores it again.
[[nodiscard]] GatewayHandler post_event_counts(std::shared_ptr<persistence::SqlSession> database);

}
