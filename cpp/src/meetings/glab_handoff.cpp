#include "meetings/glab_handoff.hpp"

#include <optional>
#include <vector>

#include "booking_access/audience_store.hpp"
#include "meetings/facility_booking.hpp"
#include "meetings/glab_handoff_store.hpp"
#include "meetings/meeting_changes.hpp"
#include "meetings/meeting_guard.hpp"
#include "meetings/meeting_refusal.hpp"
#include "meetings/meeting_store.hpp"

namespace aedilis::meetings {

namespace {

portus::Json optional_json(const std::optional<std::string>& value) {
	return value ? portus::Json(*value) : portus::Json();
}

// The snapshot of an earlier request for the same slot.
portus::Json earlier_snapshot(const std::string& stored, std::string_view slot_id) {
	portus::Json snapshot = parse_stored_json(stored);
	if (snapshot.at("slot").at("id").as_string() != slot_id) {
		throw MeetingRefusal(409, "別の日程でGLABの予定に確定済みです");
	}
	return snapshot;
}

portus::Json new_snapshot(persistence::SqlSession& session, const Meeting& meeting, const std::string& created_by) {
	const std::vector<MeetingSlot> slots = meeting.slots();
	const MeetingSlot* const slot = meeting.selected_slot ? find_slot(slots, *meeting.selected_slot) : nullptr;
	if (!slot) throw MeetingRefusal(409, "確定した候補が見つかりません");
	const std::vector<MeetingVenue> venues = meeting.venues();
	const MeetingVenue* const venue = find_venue(venues, slot->venue);
	const std::optional<std::string> facility_id = venue ? venue->facility_id : std::nullopt;
	const std::optional<std::string> reservation_id =
		facility_id ? find_linked_reservation(session, meeting.id) : std::nullopt;
	if (facility_id && !reservation_id) throw MeetingRefusal(409, "施設予約が確認できません");
	return portus::Json::object({
		{"meetingId", meeting.id},
		{"title", meeting.title},
		{"description", meeting.description},
		{"createdBy", created_by},
		{"slot", slot_json(*slot)},
		{"facilityId", optional_json(facility_id)},
		{"reservationId", optional_json(reservation_id)},
	});
}

}

portus::Json finalize_for_glab(persistence::SqlSession& session, const std::string& id, std::string_view slot_id,
	std::int64_t expected_revision, const MeetingActor& actor, std::int64_t now_ms) {
	Meeting meeting = require_meeting(session, id);
	require_owner(actor, meeting.owner_id);
	if (!actor.user_id()) throw MeetingRefusal(401, "ログインしてください");
	require_not_cancelled(meeting);
	if (const std::optional<std::string> stored = find_glab_snapshot(session, id)) {
		return earlier_snapshot(*stored, slot_id);
	}
	// GLab's events cannot be limited to a group or to one person. Never widen an audience silently.
	const booking_access::BookingAudience audience =
		booking_access::read_audience(session, booking_access::BookingResource::Meeting, id);
	if (audience.visibility != booking_access::Visibility::Public) {
		throw MeetingRefusal(400, "GLABの予定へ確定する調査は公開範囲をPublicにしてください");
	}
	require_revision(meeting.revision, expected_revision);
	if (meeting.state != kMeetingFinalized || meeting.selected_slot != slot_id) {
		finalize_meeting(session, id, slot_id, expected_revision, actor, now_ms);
		meeting = require_meeting(session, id);
	}
	portus::Json snapshot = new_snapshot(session, meeting, *actor.user_id());
	insert_glab_snapshot(session, id, snapshot.dump());
	return snapshot;
}

void cancel_for_glab(persistence::SqlSession& session, const std::string& id, const MeetingActor& actor,
	std::int64_t now_ms) {
	const Meeting meeting = require_meeting(session, id);
	require_owner(actor, meeting.owner_id);
	if (!find_glab_snapshot(session, id)) throw MeetingRefusal(409, "GLABへの引き継ぎがありません");
	if (!meeting.is_cancelled()) carry_out_cancellation(session, meeting, actor, now_ms);
}

}
