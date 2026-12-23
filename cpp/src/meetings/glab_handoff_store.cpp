#include "meetings/glab_handoff_store.hpp"

#include "meetings/meeting_refusal.hpp"

namespace aedilis::meetings {

std::optional<std::string> find_glab_snapshot(persistence::SqlSession& session, std::string_view meeting_id) {
	const std::optional<persistence::Row> row =
		session.get("SELECT snapshot_json FROM meeting_glab_handoff WHERE meeting_id=?", {meeting_id});
	if (!row) return std::nullopt;
	return row->text("snapshot_json");
}

void insert_glab_snapshot(persistence::SqlSession& session, std::string_view meeting_id,
	std::string_view snapshot_json) {
	session.run("INSERT INTO meeting_glab_handoff(meeting_id,snapshot_json) VALUES(?,?)",
		{meeting_id, snapshot_json});
}

void require_local_meeting(persistence::SqlSession& session, std::string_view meeting_id) {
	if (find_glab_snapshot(session, meeting_id)) {
		throw MeetingRefusal(409, "GLABの予定に引き継いだ会議です。中止はGLABの予定から行ってください");
	}
}

}
