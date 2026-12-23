#pragma once
// Routes that a gateway calls with its own token instead of a person's login (authorizedGateway, checkin.md §7.11).
#include <functional>
#include <memory>

#include "checkin/gateway_registry.hpp"
#include "persistence/sql_session.hpp"
#include "portus/http.hpp"

namespace aedilis::checkin {

using GatewayHandler = std::function<portus::Reply(portus::RequestContext& ctx, const Gateway& sender)>;

// 401 {"error":"unauthorized","code":"GATEWAY_TOKEN_REQUIRED"} without the token of a registered gateway, otherwise
// next(ctx, gateway). database must not be null.
[[nodiscard]] portus::Handler require_gateway(std::shared_ptr<persistence::SqlSession> database, GatewayHandler next);

}
