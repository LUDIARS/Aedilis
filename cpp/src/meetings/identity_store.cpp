#include "meetings/identity_store.hpp"

#include <utility>

#include "portus/id.hpp"

namespace aedilis::meetings {

namespace {

MeetingIdentity read_row(const persistence::Row& row) {
	return {row.text("id"), row.optional_text("user_id"), row.integer("notify") == 1};
}

}

std::vector<MeetingIdentity> list_identities_of(persistence::SqlSession& session, std::string_view user_id) {
	std::vector<MeetingIdentity> identities;
	for (const persistence::Row& row : session.all(
			"SELECT id, user_id, notify FROM meeting_identity WHERE user_id = ? ORDER BY created_at", {user_id})) {
		identities.push_back(read_row(row));
	}
	return identities;
}

std::optional<MeetingIdentity> find_identity(persistence::SqlSession& session, std::string_view id) {
	const std::optional<persistence::Row> row =
		session.get("SELECT id,user_id,notify FROM meeting_identity WHERE id=?", {id});
	if (!row) return std::nullopt;
	return read_row(*row);
}

MeetingIdentity insert_identity(persistence::SqlSession& session, std::optional<std::string> user_id,
	std::int64_t now_ms) {
	MeetingIdentity identity{.id = portus::uuidv4(), .user_id = std::move(user_id)};
	session.run("INSERT INTO meeting_identity(id,user_id,created_at) VALUES(?,?,?)",
		{identity.id, identity.user_id, now_ms});
	return identity;
}

void link_identity(persistence::SqlSession& session, std::string_view id, std::string_view user_id) {
	session.run("UPDATE meeting_identity SET user_id = ? WHERE id = ?", {user_id, id});
}

void set_notices(persistence::SqlSession& session, std::string_view user_id, bool wants_notices) {
	session.run("UPDATE meeting_identity SET notify=? WHERE user_id=?", {wants_notices ? 1 : 0, user_id});
}

}
