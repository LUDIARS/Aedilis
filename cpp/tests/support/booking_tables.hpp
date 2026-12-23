#pragma once
// The tables behind facilities and reservations, in memory. It understands only the statements of that code and
// does not check them against PostgreSQL. A transaction that throws gives back the state before it.
// Thread-safety: not thread-safe.
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "booking_access/audience.hpp"
#include "facility/facility_cache.hpp"
#include "persistence/sql_session.hpp"
#include "reservation/reservation.hpp"

namespace aedilis::testing {

struct FacilityRow {
	facility::CachedFacility cached;
	std::string source;
	std::string raw_json;
};

class BookingTables final : public persistence::SqlSession {
public:
	struct Rows {
		std::vector<reservation::Reservation> reservations;
		std::map<std::string, booking_access::BookingAudience> audiences;	// by reservation
		std::map<std::string, FacilityRow> facilities;
		std::map<std::string, std::string> meetings;	// the meeting of a reservation
		std::map<std::string, std::string> names;		// display names by user
	};

	Rows rows;
	// Called at the start of every transaction: what another request did after the checks before it.
	std::function<void()> before_transaction;
	// Every statement that contains this text fails like an unreachable database. Empty: none fails.
	std::string failing_text;

	// The stored reservation, or a failed check and an empty one.
	[[nodiscard]] const reservation::Reservation& stored(std::string_view id) const;

	[[nodiscard]] std::vector<persistence::Row> all(std::string_view sql,
		const persistence::SqlValues& values) override;
	std::uint64_t run(std::string_view sql, const persistence::SqlValues& values) override;

private:
	void run_transaction(const std::function<void(persistence::SqlSession&)>& work) override;
	void fail_if_asked(std::string_view sql) const;
};

}
