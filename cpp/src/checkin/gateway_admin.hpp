#pragma once
// Registering gateways (checkin.md §2.8, §2.9). For administrators: compose the handlers inside require_admin.
#include <memory>

#include "auth/authenticated_route.hpp"
#include "persistence/sql_session.hpp"

namespace aedilis::checkin {

// POST /api/admin/gateways. Registering a lanId again replaces its key and makes its old token useless. The new token
// is in this answer and nowhere else.
[[nodiscard]] auth::AuthenticatedHandler post_gateway(std::shared_ptr<persistence::SqlSession> database);

// GET /api/admin/gateways, without the hashes of the tokens.
[[nodiscard]] auth::AuthenticatedHandler get_gateways(std::shared_ptr<persistence::SqlSession> database);

}
