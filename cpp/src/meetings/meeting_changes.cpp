#include "meetings/meeting_changes.hpp"

#include <algorithm>
#include <utility>
#include <vector>

#include "booking_access/audience_store.hpp"
#include "meetings/facility_booking.hpp"
#include "meetings/glab_handoff_store.hpp"
#include "meetings/meeting_guard.hpp"
#include "meetings/meeting_refusal.hpp"
#include "meetings/notice_queue.hpp"
#include "meetings/response_store.hpp"

namespace aedilis::meetings {

namespace {

using booking_access::BookingResource;

// The meeting, if the actor may change the version they have seen.
Meeting require_changeable(persistence::SqlSession& session, const std::string& id, std::int64_t expected_revision,
	const MeetingActor& actor) {
	require_local_meeting(session, id);
	Meeting meeting = require_meeting(session, id);
	require_owner(actor, meeting.owner_id);
	require_revision(meeting.revision, expected_revision);
	require_not_cancelled(meeting);
	return meeting;
}

// Drop the choices for slots that are gone or were moved. Every answer gets a new version, also an unchanged one.
void drop_outdated_choices(persistence::SqlSession& session, const std::string& meeting_id, const SlotIds& kept) {
	for (const MeetingResponse& response : list_responses(session, meeting_id)) {
		replace_choices(session, response.id, keep_answers(parse_stored_json(response.answers_json), kept),
			keep_answers(parse_stored_json(response.online_json), kept));
	}
}

void tell_respondents(persistence::SqlSession& session, const std::string& meeting_id, MeetingEvent event,
	const MeetingActor& actor, std::int64_t now_ms) {
	std::vector<std::string> owner_ids;
	for (MeetingResponse& response : list_responses(session, meeting_id)) {
		owner_ids.push_back(std::move(response.owner_id));
	}
	queue_notices(session, meeting_id, event, owner_ids, actor, now_ms);
}

// The chosen slot. The organizer may have marked its venue as busy at that time.
MeetingSlot require_free_slot(const Meeting& meeting, std::string_view slot_id) {
	const std::vector<MeetingSlot> slots = meeting.slots();
	const MeetingSlot* const slot = find_slot(slots, slot_id);
	if (!slot) throw MeetingRefusal(400, "候補を選択してください");
	const std::vector<MeetingVenue> venues = meeting.venues();
	const MeetingVenue* const venue = find_venue(venues, slot->venue);
	const auto overlaps_slot = [slot](const TimeRange& busy) { return busy.overlaps(slot->time); };
	if (venue && std::ranges::any_of(venue->busy, overlaps_slot)) {
		throw MeetingRefusal(409, "その会場は予定が重複しています");
	}
	return *slot;
}

}

std::string create_meeting(persistence::SqlSession& session, const MeetingInput& input,
	const booking_access::BookingAudience& audience, const MeetingActor& actor, std::int64_t now_ms) {
	const MeetingIdentity* const owner = actor.current();
	if (!owner) throw MeetingRefusal(401, "ブラウザのCookieを有効にしてください");
	std::string id = insert_meeting(session, owner->id, input, now_ms);
	booking_access::save_audience(session, BookingResource::Meeting, id, audience);
	return id;
}

void change_meeting(persistence::SqlSession& session, const std::string& id, MeetingInput input,
	const booking_access::BookingAudience& audience, std::int64_t expected_revision, const MeetingActor& actor,
	std::int64_t now_ms) {
	const Meeting meeting = require_changeable(session, id, expected_revision, actor);
	if (!input.accepts_guests) input.accepts_guests = meeting.accepts_guests;
	drop_outdated_choices(session, id, unchanged_slots(input.slots, meeting.slots()));
	release_facility(session, id, now_ms);
	replace_plan(session, id, input, now_ms);
	tell_respondents(session, id, MeetingEvent::MeetingChanged, actor, now_ms);
	booking_access::save_audience(session, BookingResource::Meeting, id, audience);
}

void finalize_meeting(persistence::SqlSession& session, const std::string& id, std::string_view slot_id,
	std::int64_t expected_revision, const MeetingActor& actor, std::int64_t now_ms) {
	const Meeting meeting = require_changeable(session, id, expected_revision, actor);
	const MeetingSlot slot = require_free_slot(meeting, slot_id);
	reserve_facility(session, meeting, slot, actor, now_ms);
	store_final_slot(session, id, slot_id, now_ms);
	tell_respondents(session, id, MeetingEvent::MeetingFinalized, actor, now_ms);
}

void cancel_meeting(persistence::SqlSession& session, const std::string& id, std::int64_t expected_revision,
	const MeetingActor& actor, std::int64_t now_ms) {
	carry_out_cancellation(session, require_changeable(session, id, expected_revision, actor), actor, now_ms);
}

void carry_out_cancellation(persistence::SqlSession& session, const Meeting& meeting, const MeetingActor& actor,
	std::int64_t now_ms) {
	release_facility(session, meeting.id, now_ms);
	store_cancellation(session, meeting.id, now_ms);
	tell_respondents(session, meeting.id, MeetingEvent::MeetingCancelled, actor, now_ms);
}

}
