#include "meetings/meeting_guard.hpp"

#include "booking_access/audience_store.hpp"
#include "meetings/meeting_refusal.hpp"

namespace aedilis::meetings {

void require_owner(const MeetingActor& actor, std::string_view owner_id) {
	if (!actor.owns(owner_id)) throw MeetingRefusal(403, "この端末・アカウントには編集権限がありません");
}

void require_revision(std::int64_t actual, std::int64_t expected) {
	if (actual != expected) throw MeetingRefusal(409, "別の端末で変更されました。再読込してください");
}

void require_not_cancelled(const Meeting& meeting) {
	if (meeting.is_cancelled()) throw MeetingRefusal(409, "中止済みの会議です");
}

bool can_read_meeting(persistence::SqlSession& session, const MeetingActor& actor, const std::string& meeting_id,
	std::string_view owner_id) {
	const booking_access::BookingAudience audience =
		booking_access::read_audience(session, booking_access::BookingResource::Meeting, meeting_id);
	return booking_access::can_read_booking(audience, actor.principal, actor.owns(owner_id));
}

void require_readable(persistence::SqlSession& session, const MeetingActor& actor, const std::string& meeting_id) {
	const Meeting meeting = require_meeting(session, meeting_id);
	if (!can_read_meeting(session, actor, meeting_id, meeting.owner_id)) {
		throw MeetingRefusal(404, "会議が見つかりません");
	}
}

}
