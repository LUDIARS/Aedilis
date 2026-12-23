#include "meetings/meeting_store.hpp"

#include <utility>

#include "meetings/meeting_refusal.hpp"
#include "portus/id.hpp"

namespace aedilis::meetings {

std::optional<Meeting> find_meeting(persistence::SqlSession& session, std::string_view id) {
	const std::optional<persistence::Row> row = session.get("SELECT * FROM meeting_poll WHERE id = ?", {id});
	if (!row) return std::nullopt;
	return Meeting{
		.id = row->text("id"),
		.owner_id = row->text("owner_id"),
		.title = row->text("title"),
		.description = row->text("description"),
		.organizer_name = row->text("organizer_name"),
		.is_online_allowed = row->integer("online_allowed") == 1,
		.accepts_guests = row->integer("guest_responses") == 1,
		.slots_json = row->text("slots_json"),
		.venues_json = row->text("venues_json"),
		.state = row->text("state"),
		.selected_slot = row->optional_text("selected_slot"),
		.revision = row->integer("revision"),
	};
}

Meeting require_meeting(persistence::SqlSession& session, std::string_view id) {
	std::optional<Meeting> meeting = find_meeting(session, id);
	if (!meeting) throw MeetingRefusal(404, "会議が見つかりません");
	return std::move(*meeting);
}

std::string insert_meeting(persistence::SqlSession& session, std::string_view owner_id, const MeetingInput& input,
	std::int64_t now_ms) {
	std::string id = portus::uuidv4();
	session.run("INSERT INTO meeting_poll(id,owner_id,title,description,organizer_name,online_allowed,"
		"guest_responses,slots_json,venues_json,created_at,updated_at) VALUES(?,?,?,?,?,?,?,?,?,?,?)",
		{id, owner_id, input.title, input.description, input.organizer_name, input.is_online_allowed ? 1 : 0,
			input.accepts_guests.value_or(false) ? 1 : 0, slots_json(input.slots).dump(),
			venues_json(input.venues).dump(), now_ms, now_ms});
	return id;
}

void replace_plan(persistence::SqlSession& session, std::string_view id, const MeetingInput& input,
	std::int64_t now_ms) {
	session.run("UPDATE meeting_poll SET title=?,description=?,organizer_name=?,online_allowed=?,guest_responses=?,"
		"slots_json=?,venues_json=?,state='open',selected_slot=NULL,revision=revision+1,updated_at=? WHERE id=?",
		{input.title, input.description, input.organizer_name, input.is_online_allowed ? 1 : 0,
			input.accepts_guests.value_or(false) ? 1 : 0, slots_json(input.slots).dump(),
			venues_json(input.venues).dump(), now_ms, id});
}

void store_final_slot(persistence::SqlSession& session, std::string_view id, std::string_view slot_id,
	std::int64_t now_ms) {
	session.run("UPDATE meeting_poll SET state='finalized',selected_slot=?,revision=revision+1,updated_at=? "
		"WHERE id=?", {slot_id, now_ms, id});
}

void store_cancellation(persistence::SqlSession& session, std::string_view id, std::int64_t now_ms) {
	session.run("UPDATE meeting_poll SET state='cancelled',selected_slot=NULL,revision=revision+1,updated_at=? "
		"WHERE id=?", {now_ms, id});
}

std::vector<portus::Json> list_meetings_of(persistence::SqlSession& session, std::string_view identity_id) {
	std::vector<portus::Json> meetings;
	for (const persistence::Row& row : session.all(
			"SELECT DISTINCT p.id,p.title,p.state,p.updated_at FROM meeting_poll p "
			"LEFT JOIN meeting_response r ON r.meeting_id=p.id WHERE p.owner_id=? OR r.owner_id=? "
			"ORDER BY p.updated_at DESC LIMIT 100", {identity_id, identity_id})) {
		meetings.push_back(row.to_json());
	}
	return meetings;
}

std::vector<MeetingOwner> list_recent_meetings(persistence::SqlSession& session) {
	std::vector<MeetingOwner> meetings;
	for (const persistence::Row& row : session.all(
			"SELECT id,owner_id FROM meeting_poll ORDER BY updated_at DESC LIMIT 200")) {
		meetings.push_back({row.text("id"), row.text("owner_id")});
	}
	return meetings;
}

}
