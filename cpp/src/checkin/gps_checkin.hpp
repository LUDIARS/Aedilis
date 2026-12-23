#pragma once
// Recording an attendance from the place of a phone and a photo taken there (processGpsCheckin, CONTRACTS §6 G3,
// checkin.md §7.7).
#include <cstdint>
#include <expected>
#include <string>

#include "checkin/attendance.hpp"
#include "checkin/checkin_services.hpp"
#include "checkin/gps_input.hpp"
#include "checkin/gps_refusal.hpp"

namespace aedilis::checkin {

// The record has the method Gps and the assurance Low, whatever the site's minimum is. Of the photo only its hash,
// the time it was taken and the distance are stored. Throws persistence::DatabaseError.
[[nodiscard]] std::expected<CheckedIn, GpsRefusal> process_gps_checkin(const CheckinServices& services,
	const GpsInput& input, const std::string& user_id, std::int64_t now_ms);

}
