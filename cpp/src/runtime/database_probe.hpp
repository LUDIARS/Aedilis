#pragma once
// The database check behind GET /api/health (runtime.md §2.4).
#include <string_view>

#include "persistence/sql_session.hpp"

namespace aedilis::runtime {

inline constexpr std::string_view kHealthSql = "SELECT 1 AS healthy";

// Run kHealthSql outside a transaction (no advisory lock). It waits its turn behind a running transaction, as in
// Node. False for any failure: connecting over 5 s, the statement over 10 s, a lost connection, any database
// error. The failure is not logged (Node's health route swallows it too).
[[nodiscard]] bool database_reachable(persistence::SqlSession& database) noexcept;

}
