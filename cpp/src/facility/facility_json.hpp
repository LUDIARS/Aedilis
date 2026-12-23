#pragma once
// A facility as JSON, in the master file, in facility_cache.raw_json and in answers (reservation.md §7 P3, P4).
#include <vector>

#include "facility/facility.hpp"
#include "portus/json.hpp"

namespace aedilis::facility {

// The usable entries of a master: objects whose "id" and "name" are strings. Optional values of another type are left
// out. Anything but an array is an empty master.
[[nodiscard]] std::vector<Facility> read_facilities(const portus::Json& master);

// Keys in Node's order: id, name, location, capacity, equipment (each only when present), allowOverlap. The flag comes
// from the master for raw_json and from facility_cache for answers.
[[nodiscard]] portus::Json facility_json(const Facility& facility, bool allows_overlap);

}
