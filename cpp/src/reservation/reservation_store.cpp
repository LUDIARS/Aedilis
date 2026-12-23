#include "reservation/reservation_store.hpp"

#include <utility>

#include "portus/id.hpp"

namespace aedilis::reservation {

namespace {

constexpr std::string_view kSelectReservation =
	"SELECT id, facility_id, owner_user_id, start_at, end_at, purpose, state, created_at, updated_at "
	"FROM reservation ";

std::string select_where(std::string_view rest) {
	return std::string(kSelectReservation).append(rest);
}

Reservation read_row(const persistence::Row& row) {
	Reservation reservation;
	reservation.id = row.text("id");
	reservation.facility_id = row.text("facility_id");
	reservation.owner_user_id = row.text("owner_user_id");
	reservation.time = {row.integer("start_at"), row.integer("end_at")};
	reservation.purpose = row.text("purpose");
	reservation.state = row.text("state");
	reservation.created_at = row.integer("created_at");
	reservation.updated_at = row.integer("updated_at");
	return reservation;
}

std::vector<Reservation> read_rows(const std::vector<persistence::Row>& rows) {
	std::vector<Reservation> reservations;
	reservations.reserve(rows.size());
	for (const persistence::Row& row : rows) reservations.push_back(read_row(row));
	return reservations;
}

}

std::optional<Reservation> find_reservation(persistence::SqlSession& session, std::string_view id) {
	const std::optional<persistence::Row> row = session.get(select_where("WHERE id = ?"), {id});
	if (!row) return std::nullopt;
	return read_row(*row);
}

std::vector<Reservation> list_reservations(persistence::SqlSession& session, const ReservationFilter& filter) {
	std::string sql = select_where("WHERE state != 'cancelled'");
	persistence::SqlValues values;
	if (filter.facility_id) {
		sql += " AND facility_id = ?";
		values.emplace_back(*filter.facility_id);
	}
	if (filter.from) {
		sql += " AND end_at > ?";
		values.emplace_back(*filter.from);
	}
	if (filter.to) {
		sql += " AND start_at < ?";
		values.emplace_back(*filter.to);
	}
	sql += " ORDER BY start_at LIMIT 500";
	return read_rows(session.all(sql, values));
}

std::vector<Reservation> list_reservations_of(persistence::SqlSession& session, std::string_view user_id) {
	return read_rows(session.all(
		select_where("WHERE owner_user_id = ? AND state != 'cancelled' ORDER BY start_at DESC LIMIT 200"), {user_id}));
}

bool has_conflict(persistence::SqlSession& session, std::string_view facility_id, const TimeSpan& time,
	std::string_view ignored_id) {
	// Node reads every overlapping row and counts them. One is enough, and the number of rows here is limited.
	return session.get(
		"SELECT 1 AS found FROM reservation WHERE facility_id = ? AND state != 'cancelled' AND start_at < ? "
		"AND end_at > ? AND id != ? LIMIT 1",
		{facility_id, time.end_at, time.start_at, ignored_id}).has_value();
}

std::optional<std::string> find_confirmed_reservation_id(persistence::SqlSession& session, std::string_view user_id,
	std::string_view facility_id, std::int64_t at_ms) {
	const std::optional<persistence::Row> row = session.get(
		"SELECT id FROM reservation WHERE owner_user_id = ? AND facility_id = ? AND state = 'confirmed' "
		"AND start_at <= ? AND end_at > ? ORDER BY start_at DESC LIMIT 1",
		{user_id, facility_id, at_ms, at_ms});
	if (!row) return std::nullopt;
	return row->text("id");
}

Reservation insert_reservation(persistence::SqlSession& session, std::string facility_id, std::string owner_user_id,
	const TimeSpan& time, std::string purpose, std::int64_t now_ms) {
	Reservation created;
	created.id = portus::uuidv4();
	created.facility_id = std::move(facility_id);
	created.owner_user_id = std::move(owner_user_id);
	created.time = time;
	created.purpose = std::move(purpose);
	created.state = kConfirmed;
	created.created_at = now_ms;
	created.updated_at = now_ms;
	session.run(
		"INSERT INTO reservation (id, facility_id, owner_user_id, start_at, end_at, purpose, state, created_at, "
		"updated_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)",
		{created.id, created.facility_id, created.owner_user_id, created.time.start_at, created.time.end_at,
			created.purpose, created.state, created.created_at, created.updated_at});
	return created;
}

void save_reservation(persistence::SqlSession& session, const Reservation& reservation) {
	session.run(
		"UPDATE reservation SET start_at = ?, end_at = ?, purpose = ?, state = ?, updated_at = ? WHERE id = ?",
		{reservation.time.start_at, reservation.time.end_at, reservation.purpose, reservation.state,
			reservation.updated_at, reservation.id});
}

std::optional<std::string> meeting_of_reservation(persistence::SqlSession& session, std::string_view id) {
	const std::optional<persistence::Row> row =
		session.get("SELECT meeting_id FROM meeting_facility_reservation WHERE reservation_id = ?", {id});
	if (!row) return std::nullopt;
	return row->text("meeting_id");
}

}
