#include "meetings/response_store.hpp"

#include <utility>

#include "meetings/meeting_refusal.hpp"
#include "portus/id.hpp"

namespace aedilis::meetings {

namespace {

MeetingResponse read_row(const persistence::Row& row) {
	return {
		.id = row.text("id"),
		.owner_id = row.text("owner_id"),
		.name = row.text("name"),
		.comment = row.text("comment"),
		.topic = row.text("topic"),
		.answers_json = row.text("answers_json"),
		.is_online_by_default = row.integer("default_online") == 1,
		.online_json = row.text("online_json"),
		.revision = row.integer("revision"),
	};
}

}

std::vector<MeetingResponse> list_responses(persistence::SqlSession& session, std::string_view meeting_id) {
	std::vector<MeetingResponse> responses;
	for (const persistence::Row& row : session.all(
			"SELECT * FROM meeting_response WHERE meeting_id = ? ORDER BY id", {meeting_id})) {
		responses.push_back(read_row(row));
	}
	return responses;
}

std::optional<MeetingResponse> find_response(persistence::SqlSession& session, std::string_view meeting_id,
	std::string_view id) {
	const std::optional<persistence::Row> row =
		session.get("SELECT * FROM meeting_response WHERE id=? AND meeting_id=?", {id, meeting_id});
	if (!row) return std::nullopt;
	return read_row(*row);
}

MeetingResponse require_response(persistence::SqlSession& session, std::string_view meeting_id,
	std::string_view id) {
	std::optional<MeetingResponse> response = find_response(session, meeting_id, id);
	if (!response) throw MeetingRefusal(404, "回答が見つかりません");
	return std::move(*response);
}

void insert_response(persistence::SqlSession& session, std::string_view meeting_id, std::string_view owner_id,
	const ResponseInput& input) {
	session.run("INSERT INTO meeting_response(id,meeting_id,owner_id,name,comment,topic,answers_json,"
		"default_online,online_json) VALUES(?,?,?,?,?,?,?,?,?)",
		{portus::uuidv4(), meeting_id, owner_id, input.name, input.comment, input.topic, input.answers.dump(),
			input.is_online_by_default ? 1 : 0, input.online.dump()});
}

void replace_response(persistence::SqlSession& session, std::string_view id, const ResponseInput& input) {
	session.run("UPDATE meeting_response SET name=?,comment=?,topic=?,answers_json=?,default_online=?,"
		"online_json=?,revision=revision+1 WHERE id=?",
		{input.name, input.comment, input.topic, input.answers.dump(), input.is_online_by_default ? 1 : 0,
			input.online.dump(), id});
}

void replace_choices(persistence::SqlSession& session, std::string_view id, const portus::Json& answers,
	const portus::Json& online) {
	session.run("UPDATE meeting_response SET answers_json = ?, online_json = ?, revision = revision + 1 WHERE id = ?",
		{answers.dump(), online.dump(), id});
}

void remove_response(persistence::SqlSession& session, std::string_view id) {
	session.run("DELETE FROM meeting_response WHERE id=?", {id});
}

}
