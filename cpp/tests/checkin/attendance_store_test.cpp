// The attendance records (test/checkin.test.ts, checkin.md §9.1).
#include "checkin/attendance_store.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "support/checkin_tables.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::checkin;
using aedilis::testing::CheckinTables;

NewAttendance attendance(std::string nonce, std::int64_t checked_in_at = 1000) {
	NewAttendance record;
	record.user_id = "user-alice";
	record.facility_id = "room-101";
	record.lan_id = "lan-1";
	record.checked_in_at = checked_in_at;
	record.nonce = std::move(nonce);
	return record;
}

}

AEDILIS_TEST(attendance_is_listed_as_the_api_shows_it) {
	CheckinTables tables;
	const std::optional<std::string> id = insert_attendance(tables, attendance("n1"), 2000);
	CHECK(id.has_value());
	const std::vector<aedilis::persistence::Row> rows = list_attendance_of(tables, "user-alice");
	CHECK(rows.size() == 1);
	if (rows.size() != 1) return;
	CHECK(rows.front().to_json().dump() == R"({"id":")" + id.value_or("")
		+ R"(","user_id":"user-alice","facility_id":"room-101","lan_id":"lan-1","checked_in_at":1000,)"
		R"("reservation_id":null,"nonce":"n1","method":"passkey","assurance":"medium","created_at":2000})");
	CHECK(list_attendance_of(tables, "user-bob").empty());
}

AEDILIS_TEST(attendance_nonce_is_used_once) {
	CheckinTables tables;
	CHECK(insert_attendance(tables, attendance("dup"), 1).has_value());
	NewAttendance other = attendance("dup");
	other.user_id = "user-bob";
	CHECK(!insert_attendance(tables, other, 1));
	CHECK(tables.rows.attendance.size() == 1);
}

AEDILIS_TEST(attendance_is_filtered_and_the_latest_comes_first) {
	CheckinTables tables;
	for (const std::int64_t time : {1000, 3000, 2000}) {
		static_cast<void>(insert_attendance(tables, attendance("n" + std::to_string(time), time), 1));
	}
	NewAttendance elsewhere = attendance("other", 2500);
	elsewhere.facility_id = "room-b";
	static_cast<void>(insert_attendance(tables, elsewhere, 1));
	const auto nonces = [&tables](const AttendanceFilter& filter) {
		std::string joined;
		for (const aedilis::persistence::Row& row : list_attendance(tables, filter)) joined += row.text("nonce") + " ";
		return joined;
	};
	CHECK(nonces({}) == "n3000 other n2000 n1000 ");
	CHECK(nonces({.facility_id = "room-101", .from = {}, .to = {}}) == "n3000 n2000 n1000 ");
	CHECK(nonces({.facility_id = {}, .from = 2000, .to = 3000}) == "other n2000 ");
}
