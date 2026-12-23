#include "support/meeting_tables.hpp"

#include <optional>
#include <utility>

#include "persistence/db_error.hpp"
#include "support/test.hpp"

namespace aedilis::testing {

namespace {

template<class Item>
const Item& only_one(const std::vector<Item>& items, const char* problem) {
	static const Item kMissing;
	if (items.size() == 1) return items.front();
	report_failure(__FILE__, __LINE__, problem);
	return kMissing;
}

}

const StoredMeeting& MeetingTables::meeting() const {
	return only_one(rows.meetings, "there is not exactly one meeting");
}

const StoredResponse& MeetingTables::response() const {
	return only_one(rows.responses, "there is not exactly one answer");
}

std::vector<persistence::Row> MeetingTables::all(std::string_view sql, const persistence::SqlValues& values) {
	fail_if_asked(sql);
	std::optional<std::vector<persistence::Row>> found = run_meeting_query(rows, sql, values);
	if (!found) found = run_meet_query(meet, sql, values);
	return found ? std::move(*found) : booking.all(sql, values);
}

std::uint64_t MeetingTables::run(std::string_view sql, const persistence::SqlValues& values) {
	fail_if_asked(sql);
	if (on_change) on_change();
	std::optional<std::uint64_t> changed = run_meeting_command(rows, sql, values);
	if (!changed) changed = run_meet_command(meet, sql, values);
	return changed ? *changed : booking.run(sql, values);
}

void MeetingTables::run_transaction(const std::function<void(persistence::SqlSession&)>& work) {
	MeetingRows rows_before = rows;
	MeetRows meet_before = meet;
	BookingTables::Rows booking_before = booking.rows;
	++open_transactions_;
	try {
		work(*this);
	} catch (...) {
		--open_transactions_;
		rows = std::move(rows_before);
		meet = std::move(meet_before);
		booking.rows = std::move(booking_before);
		throw;
	}
	--open_transactions_;
}

void MeetingTables::fail_if_asked(std::string_view sql) const {
	if (!failing_text.empty() && sql.contains(failing_text)) throw persistence::DatabaseError("");
}

}
