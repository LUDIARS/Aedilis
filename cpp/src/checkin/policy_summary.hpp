#pragma once
// What the administrators' list says about how people check in (getAttendancePolicySummary, checkin.md §7.13).
#include <cstdint>

#include "persistence/sql_session.hpp"
#include "portus/json.hpp"

namespace aedilis::checkin {

// {"staffOverrideCount":n,"passkeyOnlyStreakUsers":[{"userId":…,"days":n}]}: the number of records made by staff, and
// the people whose longest run of days in a row (UTC) with nothing but passkey check-ins has at least min_days days.
// Throws persistence::DatabaseError.
[[nodiscard]] portus::Json attendance_policy_summary(persistence::SqlSession& session, std::int64_t min_days);

}
