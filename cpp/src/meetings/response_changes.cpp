#include "meetings/response_changes.hpp"

#include <algorithm>
#include <vector>

#include "meetings/meeting_guard.hpp"
#include "meetings/meeting_refusal.hpp"
#include "meetings/meeting_store.hpp"
#include "meetings/notice_queue.hpp"
#include "meetings/participation_policy.hpp"
#include "meetings/response_store.hpp"

namespace aedilis::meetings {

namespace {

struct OpenMeeting {
	Meeting meeting;
	std::string respondent_id;	// the identity the actor answers as
};

// The meeting, if the actor may answer the version they have seen.
OpenMeeting require_answerable(persistence::SqlSession& session, const std::string& meeting_id,
	std::int64_t meeting_revision, const MeetingActor& actor) {
	Meeting meeting = require_meeting(session, meeting_id);
	require_revision(meeting.revision, meeting_revision);
	if (meeting.state != kMeetingOpen) throw MeetingRefusal(409, "この会議の回答受付は終了しています");
	require_responder(meeting.accepts_guests, actor);
	const MeetingIdentity* const respondent = actor.current();
	if (!respondent) throw MeetingRefusal(401, "Cookieを有効にしてください");
	return {std::move(meeting), respondent->id};
}

}

void add_response(persistence::SqlSession& session, const std::string& meeting_id, const ResponseInput& input,
	std::int64_t meeting_revision, const MeetingActor& actor, std::int64_t now_ms) {
	const OpenMeeting open = require_answerable(session, meeting_id, meeting_revision, actor);
	const std::vector<MeetingResponse> responses = list_responses(session, meeting_id);
	const auto is_own = [&actor](const MeetingResponse& response) { return actor.owns(response.owner_id); };
	if (std::ranges::any_of(responses, is_own)) {
		throw MeetingRefusal(409, "回答済みです。自分の回答を編集してください");
	}
	if (responses.size() >= kMaxResponses) throw MeetingRefusal(409, "参加者の上限に達しました");
	insert_response(session, meeting_id, open.respondent_id, input);
	queue_notices(session, meeting_id, MeetingEvent::ResponseAdded, {open.meeting.owner_id}, actor, now_ms);
}

void change_response(persistence::SqlSession& session, const std::string& meeting_id, const ResponseVersion& response,
	const ResponseInput& input, std::int64_t meeting_revision, const MeetingActor& actor, std::int64_t now_ms) {
	const OpenMeeting open = require_answerable(session, meeting_id, meeting_revision, actor);
	const MeetingResponse stored = require_response(session, meeting_id, response.id);
	require_owner(actor, stored.owner_id);
	require_revision(stored.revision, response.revision);
	replace_response(session, stored.id, input);
	queue_notices(session, meeting_id, MeetingEvent::ResponseChanged, {open.meeting.owner_id}, actor, now_ms);
}

void delete_response(persistence::SqlSession& session, const std::string& meeting_id,
	const ResponseVersion& response, const MeetingActor& actor, std::int64_t now_ms) {
	const MeetingResponse stored = require_response(session, meeting_id, response.id);
	require_owner(actor, stored.owner_id);
	require_revision(stored.revision, response.revision);
	remove_response(session, stored.id);
	queue_notices(session, meeting_id, MeetingEvent::ResponseDeleted, {require_meeting(session, meeting_id).owner_id},
		actor, now_ms);
}

}
