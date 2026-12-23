#pragma once
// GET /api/me: the caller's own identity and admin flag (auth.md §2.1).
#include <memory>

#include "auth/token_verifier.hpp"
#include "persistence/sql_session.hpp"
#include "portus/http.hpp"

namespace aedilis::auth {

inline constexpr const char* kMePath = "/api/me";

// Requires a login. A non-empty display name is stored in user_display_cache first (others' reservations show it);
// a database failure there is 500, as in Node. HEAD is answered by the same row and also stores the name.
// Neither pointer may be null.
[[nodiscard]] portus::RouteDef me_route(std::shared_ptr<const TokenVerifier> verifier,
	std::shared_ptr<persistence::SqlSession> database);

}
