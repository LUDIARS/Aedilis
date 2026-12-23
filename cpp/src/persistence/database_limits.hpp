#pragma once
// The PostgreSQL pool policy of Node (server/persistence/postgres.ts, runtime.md §3.4) and the limits the C++
// service adds to it.
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "portus/db.hpp"

namespace aedilis::persistence {

inline constexpr std::size_t kPoolCapacity = 4;
inline constexpr std::chrono::milliseconds kAcquireTimeout{5000};
inline constexpr std::chrono::milliseconds kStatementTimeout{10000};
inline constexpr std::chrono::milliseconds kIdleTimeout{30000};
inline constexpr std::string_view kApplicationName = "aedilis";

// From BEGIN to COMMIT. Node has no limit for the whole transaction, only 10 s for each statement. Work inside a
// transaction may call other services (10 s each), and every other database operation waits for it.
inline constexpr std::chrono::milliseconds kTransactionTimeout{60000};
// How long a stop waits for leased sessions after the HTTP server has drained.
inline constexpr std::chrono::milliseconds kCloseTimeout{5000};

// Advisory lock taken by every write and consistency read: pg_advisory_xact_lock(17502, 2).
// The data transfer (scripts/site/postgres-transfer.mjs) uses (17502, 1).
inline constexpr std::int32_t kAdvisoryLockKey1 = 17502;
inline constexpr std::int32_t kAdvisoryLockKey2 = 2;

// Rows one statement may return. Node has no limit; the long lists of the service end at 500 rows.
inline constexpr std::size_t kMaxRows = portus::db_max_rows;

}
