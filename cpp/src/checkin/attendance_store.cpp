#include "checkin/attendance_store.hpp"

#include "portus/id.hpp"

namespace aedilis::checkin {

namespace {

constexpr std::string_view kSelectAttendance =
	"SELECT id, user_id, facility_id, lan_id, checked_in_at, reservation_id, nonce, method, assurance, created_at "
	"FROM attendance ";

}

std::optional<std::string> insert_attendance(persistence::SqlSession& session, const NewAttendance& attendance,
	std::int64_t now_ms) {
	std::string id = portus::uuidv4();
	// The unique index on nonce decides, also between two requests at the same time.
	const std::uint64_t added = session.run(
		"INSERT INTO attendance (id, user_id, facility_id, lan_id, checked_in_at, reservation_id, nonce, method, "
		"assurance, created_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?) ON CONFLICT DO NOTHING",
		{id, attendance.user_id, attendance.facility_id, attendance.lan_id, attendance.checked_in_at,
			attendance.reservation_id, attendance.nonce, to_text(attendance.method), to_text(attendance.assurance),
			now_ms});
	if (added == 0) return std::nullopt;
	return id;
}

std::vector<persistence::Row> list_attendance(persistence::SqlSession& session, const AttendanceFilter& filter) {
	std::string sql = std::string(kSelectAttendance).append("WHERE 1 = 1");
	persistence::SqlValues values;
	if (filter.facility_id) {
		sql += " AND facility_id = ?";
		values.emplace_back(*filter.facility_id);
	}
	if (filter.from) {
		sql += " AND checked_in_at >= ?";
		values.emplace_back(*filter.from);
	}
	if (filter.to) {
		sql += " AND checked_in_at < ?";
		values.emplace_back(*filter.to);
	}
	sql += " ORDER BY checked_in_at DESC LIMIT 500";
	return session.all(sql, values);
}

std::vector<persistence::Row> list_attendance_of(persistence::SqlSession& session, std::string_view user_id) {
	return session.all(
		std::string(kSelectAttendance).append("WHERE user_id = ? ORDER BY checked_in_at DESC LIMIT 200"), {user_id});
}

}
