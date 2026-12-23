#pragma once
// The tables behind the check-in, in memory. It understands only the statements of that code and does not check them
// against PostgreSQL. A transaction that throws gives back the state before it.
// Thread-safety: not thread-safe.
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "checkin/attendance.hpp"
#include "checkin/gateway_registry.hpp"
#include "persistence/sql_session.hpp"
#include "reservation/reservation.hpp"

namespace aedilis::testing {

struct StoredAttendance {
	std::string id;
	checkin::NewAttendance record;
	std::int64_t created_at = 0;
};

// The columns that were written and their values as text.
using StoredColumns = std::map<std::string, std::string>;

class CheckinTables final : public persistence::SqlSession {
public:
	struct Rows {
		std::vector<checkin::Gateway> gateways;
		std::vector<StoredAttendance> attendance;
		std::vector<StoredColumns> photos;
		std::vector<StoredColumns> event_summaries;
		std::vector<reservation::Reservation> reservations;
	};

	Rows rows;
	// What PostgreSQL would answer for the people with a run of passkey days, and the least length it was asked for.
	std::string streaks = "[]";
	std::int64_t asked_streak_days = 0;
	// Called at the start of every transaction: what another request did after the checks before it.
	std::function<void()> before_transaction;

	[[nodiscard]] std::vector<persistence::Row> all(std::string_view sql,
		const persistence::SqlValues& values) override;
	std::uint64_t run(std::string_view sql, const persistence::SqlValues& values) override;

private:
	void run_transaction(const std::function<void(persistence::SqlSession&)>& work) override;
};

}
