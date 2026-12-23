#include "meetings/notice_queue.hpp"

#include <optional>
#include <set>

#include "portus/id.hpp"

namespace aedilis::meetings {

namespace {

// The user who wants to hear about the identity's meetings, if any.
std::optional<std::string> notified_user(persistence::SqlSession& session, const std::string& owner_id) {
	const std::optional<persistence::Row> row =
		session.get("SELECT user_id FROM meeting_identity WHERE id=? AND notify=1", {owner_id});
	if (!row) return std::nullopt;
	return row->optional_text("user_id");
}

}

std::string_view to_text(MeetingEvent event) noexcept {
	switch (event) {
	case MeetingEvent::ResponseAdded: return "response_added";
	case MeetingEvent::ResponseChanged: return "response_changed";
	case MeetingEvent::ResponseDeleted: return "response_deleted";
	case MeetingEvent::MeetingChanged: return "meeting_changed";
	case MeetingEvent::MeetingFinalized: return "meeting_finalized";
	case MeetingEvent::MeetingCancelled: return "meeting_cancelled";
	}
	return "";
}

void queue_notices(persistence::SqlSession& session, std::string_view meeting_id, MeetingEvent event,
	const std::vector<std::string>& owner_ids, const MeetingActor& actor, std::int64_t now_ms) {
	std::set<std::string> users;
	for (const std::string& owner_id : owner_ids) {
		if (actor.owns(owner_id)) continue;
		const std::optional<std::string> user_id = notified_user(session, owner_id);
		// One notice for each user, however many identities they answered with.
		if (!user_id || user_id->empty() || !users.insert(*user_id).second) continue;
		session.run("INSERT INTO meeting_outbox(id,meeting_id,recipient_id,event,due_at,created_at) "
			"VALUES(?,?,?,?,?,?)", {portus::uuidv4(), meeting_id, owner_id, to_text(event), now_ms, now_ms});
	}
}

}
