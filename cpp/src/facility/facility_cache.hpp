#pragma once
// facility_cache: the last seen state of each facility, and the authority for whether its bookings may overlap
// (reservation.md §3.3, §7 P12 I4).
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "facility/facility.hpp"
#include "persistence/sql_session.hpp"

namespace aedilis::facility {

struct CachedFacility {
	std::string display_name;
	bool allows_overlap = false;
};

[[nodiscard]] std::optional<CachedFacility> find_cached_facility(persistence::SqlSession& session,
	std::string_view id);

// Store the facility as the master describes it now. The overlap flag is taken from the master only when the
// facility is new. Returns the flag that counts.
bool sync_facility_cache(persistence::SqlSession& session, std::string_view source_name, const Facility& facility,
	std::int64_t now_ms);

// An administrator's decision. Does nothing for a facility that has not been cached.
void set_facility_overlap(persistence::SqlSession& session, std::string_view id, bool allows_overlap);

}
