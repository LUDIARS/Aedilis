#include "checkin/gps_photo_store.hpp"

namespace aedilis::checkin {

bool is_photo_used(persistence::SqlSession& session, const GpsPhoto& photo) {
	return session.get(
		"SELECT 1 AS found FROM gps_checkin_photo "
		"WHERE photo_sha256 = ? OR (user_id = ? AND exif_taken_at = ?) LIMIT 1",
		{photo.sha256, photo.user_id, photo.taken_at}).has_value();
}

bool insert_used_photo(persistence::SqlSession& session, const GpsPhoto& photo, double distance_m,
	const std::string& attendance_id, std::int64_t now_ms) {
	return session.run(
		"INSERT INTO gps_checkin_photo (photo_sha256, user_id, exif_taken_at, result, distance_m, attendance_id, "
		"created_at) VALUES (?, ?, ?, 'accepted', ?, ?, ?) ON CONFLICT DO NOTHING",
		{photo.sha256, photo.user_id, photo.taken_at, distance_m, attendance_id, now_ms}) > 0;
}

}
