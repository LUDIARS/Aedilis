#pragma once
// The attendance table (checkin.md §3). Records are only added.
// Every function throws persistence::DatabaseError.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "checkin/attendance.hpp"
#include "persistence/sql_session.hpp"

namespace aedilis::checkin {

// The ID of the new record, or nullopt when the nonce is stored already.
[[nodiscard]] std::optional<std::string> insert_attendance(persistence::SqlSession& session,
	const NewAttendance& attendance, std::int64_t now_ms);

// Every condition that is set must hold.
struct AttendanceFilter {
	std::optional<std::string> facility_id;
	std::optional<std::int64_t> from;	// checked in at this time or later
	std::optional<std::int64_t> to;		// checked in before this time
};

// The rows as the API shows them, the latest check-in first: at most 500 here and 200 for one person.
[[nodiscard]] std::vector<persistence::Row> list_attendance(persistence::SqlSession& session,
	const AttendanceFilter& filter = {});
[[nodiscard]] std::vector<persistence::Row> list_attendance_of(persistence::SqlSession& session,
	std::string_view user_id);

}
