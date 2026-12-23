// The statements sent for reservations. test/db.test.ts checks their effect on SQLite; here only the text and the
// order of the values can be checked.
#include "reservation/reservation_store.hpp"

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "persistence/database.hpp"
#include "persistence/value_codec.hpp"
#include "support/fake_database.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::reservation;
using aedilis::persistence::kOidInt4;
using aedilis::persistence::kOidInt8;
using aedilis::persistence::kOidText;

using Values = std::vector<std::string>;

struct Sent {
	std::string sql;
	Values values;
};

// Remembers the last statement about reservations and answers it with reply.
class Recorder {
public:
	explicit Recorder(aedilis::testing::FakeStatement reply = {})
		: database(std::make_shared<aedilis::testing::FakePool>(
			[this, reply = std::move(reply)](const portus::DbQuery& query, portus::DbResult& result) {
				if (!query.sql.contains("reservation")) return;
				sent.sql = query.sql;
				sent.values.clear();
				for (const portus::DbText& value : query.params) sent.values.emplace_back(value.value_or("NULL"));
				if (reply) reply(query, result);
			})) {}
	Recorder(const Recorder&) = delete;
	Recorder& operator=(const Recorder&) = delete;

	Sent sent;
	aedilis::persistence::Database database;
};

void answer_one_reservation(const portus::DbQuery&, portus::DbResult& result) {
	aedilis::testing::answer(result,
		{{"id", kOidText}, {"facility_id", kOidText}, {"owner_user_id", kOidText}, {"start_at", kOidInt8},
			{"end_at", kOidInt8}, {"purpose", kOidText}, {"state", kOidText}, {"created_at", kOidInt8},
			{"updated_at", kOidInt8}},
		{{"one", "room-a", "alice", "60000", "120000", "定例", "confirmed", "5", "6"}});
}

}

AEDILIS_TEST(reservation_row_is_read) {
	Recorder recorder(&answer_one_reservation);
	const std::optional<Reservation> found = find_reservation(recorder.database, "one");
	CHECK(found == (Reservation{"one", "room-a", "alice", {60000, 120000}, "定例", "confirmed", 5, 6}));
	CHECK(recorder.sent.sql.ends_with("FROM reservation WHERE id = $1"));
	CHECK(recorder.sent.values == Values({"one"}));
}

AEDILIS_TEST(reservation_list_uses_only_the_given_conditions) {
	Recorder recorder;
	static_cast<void>(list_reservations(recorder.database));
	CHECK(recorder.sent.sql.ends_with("FROM reservation WHERE state != 'cancelled' ORDER BY start_at LIMIT 500"));
	CHECK(recorder.sent.values.empty());
	static_cast<void>(list_reservations(recorder.database, {.facility_id = "room-a", .from = 0, .to = 60000}));
	CHECK(recorder.sent.sql.ends_with("FROM reservation WHERE state != 'cancelled' AND facility_id = $1 AND end_at > $2 "
		"AND start_at < $3 ORDER BY start_at LIMIT 500"));
	CHECK(recorder.sent.values == Values({"room-a", "0", "60000"}));
	static_cast<void>(list_reservations_of(recorder.database, "alice"));
	CHECK(recorder.sent.sql.ends_with("WHERE owner_user_id = $1 AND state != 'cancelled' ORDER BY start_at DESC LIMIT 200"));
	CHECK(recorder.sent.values == Values({"alice"}));
}

// [start, end) overlap: the other one starts before this end and ends after this start.
AEDILIS_TEST(reservation_conflict_compares_start_with_end) {
	Recorder none;
	CHECK(!has_conflict(none.database, "room-a", {60000, 120000}));
	CHECK(none.sent.sql == "SELECT 1 AS found FROM reservation WHERE facility_id = $1 AND state != 'cancelled' "
		"AND start_at < $2 AND end_at > $3 AND id != $4 LIMIT 1");
	CHECK(none.sent.values == Values({"room-a", "120000", "60000", ""}));
	Recorder one([](const portus::DbQuery&, portus::DbResult& result) {
		aedilis::testing::answer(result, {{"found", kOidInt4}}, {{"1"}});
	});
	CHECK(has_conflict(one.database, "room-a", {60000, 120000}, "own"));
	CHECK(one.sent.values.back() == "own");
}

AEDILIS_TEST(reservation_is_stored_as_confirmed) {
	Recorder recorder;
	const Reservation created = insert_reservation(recorder.database, "room-a", "alice", {60000, 120000}, "", 7);
	CHECK(created.id.size() == 36 && created.state == kConfirmed);
	CHECK(recorder.sent.sql.starts_with("INSERT INTO reservation (id, facility_id, owner_user_id, start_at, end_at, "
		"purpose, state, created_at, updated_at) "));
	CHECK(recorder.sent.values == Values({created.id, "room-a", "alice", "60000", "120000", "", "confirmed", "7", "7"}));
}

AEDILIS_TEST(reservation_changes_are_stored) {
	Recorder recorder;
	save_reservation(recorder.database, {"one", "room-a", "alice", {60000, 120000}, "p", "cancelled", 5, 8});
	CHECK(recorder.sent.sql
		== "UPDATE reservation SET start_at = $1, end_at = $2, purpose = $3, state = $4, updated_at = $5 WHERE id = $6");
	CHECK(recorder.sent.values == Values({"60000", "120000", "p", "cancelled", "8", "one"}));
}

AEDILIS_TEST(reservation_that_covers_a_time_is_found) {
	Recorder none;
	CHECK(!find_confirmed_reservation_id(none.database, "alice", "room-a", 90000));
	CHECK(none.sent.sql == "SELECT id FROM reservation WHERE owner_user_id = $1 AND facility_id = $2 "
		"AND state = 'confirmed' AND start_at <= $3 AND end_at > $4 ORDER BY start_at DESC LIMIT 1");
	CHECK(none.sent.values == Values({"alice", "room-a", "90000", "90000"}));
	Recorder one([](const portus::DbQuery&, portus::DbResult& result) {
		aedilis::testing::answer(result, {{"id", kOidText}}, {{"one"}});
	});
	CHECK(find_confirmed_reservation_id(one.database, "alice", "room-a", 90000) == "one");
}
