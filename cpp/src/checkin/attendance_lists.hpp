#pragma once
// The lists of recorded attendances (checkin.md §2.6, §2.7).
#include <memory>

#include "auth/authenticated_route.hpp"
#include "checkin/checkin_services.hpp"
#include "persistence/sql_session.hpp"

namespace aedilis::checkin {

// GET /api/checkin/mine: the caller's own, at most 200.
[[nodiscard]] auth::AuthenticatedHandler list_own_attendance(std::shared_ptr<persistence::SqlSession> database);

// GET /api/checkin?facility=&from=&to=: everybody's, at most 500, each with the person's profile or null, and the policy
// summary. For administrators: compose it inside require_admin. from and to are read as JavaScript's Number() does;
// a text that is no number is ignored and a number that is not a whole int8 throws std::range_error (500, as in Node).
[[nodiscard]] auth::AuthenticatedHandler list_all_attendance(CheckinServices services);

}
