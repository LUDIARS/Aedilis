#pragma once
// GET /api/health (runtime.md §2.4). No authentication; the body, query and cookies are not read.
#include <memory>

#include "persistence/sql_session.hpp"
#include "portus/http.hpp"
#include "runtime/health_body.hpp"

namespace aedilis::runtime {

inline constexpr const char* kHealthPath = "/api/health";

// The route shares the database, which must not be null. HEAD is answered by the same row
// (RouterOptions::head_uses_get).
[[nodiscard]] portus::RouteDef health_route(HealthFacts facts, std::shared_ptr<persistence::SqlSession> database);

}
