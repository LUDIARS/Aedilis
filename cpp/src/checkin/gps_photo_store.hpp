#pragma once
// The gps_checkin_photo table, which keeps one photo from being used twice (CONTRACTS §6 G3-6, checkin.md §3).
// It holds a hash and the time of the photo, never the photo or the place in its Exif data.
// Every function throws persistence::DatabaseError.
#include <cstdint>
#include <string>

#include "persistence/sql_session.hpp"

namespace aedilis::checkin {

struct GpsPhoto {
	std::string sha256;	// lower-case hex
	std::string user_id;
	std::int64_t taken_at = 0;
};

// Whether the photo, or another one that the person took at the same time, has been used.
[[nodiscard]] bool is_photo_used(persistence::SqlSession& session, const GpsPhoto& photo);

// Record an accepted photo. False, without a change, when it is used already.
[[nodiscard]] bool insert_used_photo(persistence::SqlSession& session, const GpsPhoto& photo, double distance_m,
	const std::string& attendance_id, std::int64_t now_ms);

}
