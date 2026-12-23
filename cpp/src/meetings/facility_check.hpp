#pragma once
// The facilities a meeting may name as venues (facilities.ts; meetings-core.md §7.6).
#include <cstdint>
#include <vector>

#include "facility/facility.hpp"
#include "meetings/meeting_plan.hpp"
#include "persistence/sql_session.hpp"
#include "portus/json.hpp"

namespace aedilis::meetings {

// [{id, name}, …]. Anybody may read the list, so it leaves out locations and equipment.
[[nodiscard]] portus::Json public_facilities(const facility::FacilitySource& source);

// Check that the master still has every facility among the venues under the same name, and refresh facility_cache,
// which a later reservation relies on. Throws MeetingRefusal (400) and persistence::DatabaseError.
void check_facilities(persistence::SqlSession& session, const facility::FacilitySource& source,
	const std::vector<MeetingVenue>& venues, std::int64_t now_ms);

}
