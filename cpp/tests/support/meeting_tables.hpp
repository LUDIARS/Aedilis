#pragma once
// The tables behind the meetings and managed Meet, in memory, with those of the facilities and reservations. It
// understands only the statements of that code and does not check them against PostgreSQL. A transaction that throws
// gives back the state before it. Thread-safety: not thread-safe.
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "persistence/sql_session.hpp"
#include "support/booking_tables.hpp"
#include "support/meet_rows.hpp"
#include "support/meeting_rows.hpp"

namespace aedilis::testing {

class MeetingTables final : public persistence::SqlSession {
public:
	MeetingRows rows;
	MeetRows meet;
	BookingTables booking;	// facilities, reservations and the audience of both kinds of booking
	// Every statement that contains this text fails like an unreachable database. Empty: none fails.
	std::string failing_text;
	// Called before every change: what happens elsewhere while a request is at work. May be empty.
	std::function<void()> on_change;

	// Whether a transaction is open.
	[[nodiscard]] bool is_in_transaction() const noexcept { return open_transactions_ > 0; }

	// The only meeting or answer, or a failed check and an empty one.
	[[nodiscard]] const StoredMeeting& meeting() const;
	[[nodiscard]] const StoredResponse& response() const;

	[[nodiscard]] std::vector<persistence::Row> all(std::string_view sql,
		const persistence::SqlValues& values) override;
	std::uint64_t run(std::string_view sql, const persistence::SqlValues& values) override;

private:
	void run_transaction(const std::function<void(persistence::SqlSession&)>& work) override;
	void fail_if_asked(std::string_view sql) const;

	int open_transactions_ = 0;
};

}
