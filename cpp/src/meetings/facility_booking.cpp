#include "meetings/facility_booking.hpp"

#include <vector>

#include "booking_access/audience_store.hpp"
#include "facility/facility_cache.hpp"
#include "meetings/meeting_refusal.hpp"
#include "reservation/minute_time.hpp"
#include "reservation/reservation_store.hpp"

namespace aedilis::meetings {

namespace {

using booking_access::BookingResource;

// The slot in whole minutes, as every reservation.
reservation::TimeSpan reservation_time(const MeetingSlot& slot) {
	const std::optional<std::int64_t> start_at = reservation::parse_minute(portus::Json(slot.time.start_at), {});
	const std::optional<std::int64_t> end_at = reservation::parse_minute(portus::Json(slot.time.end_at), {});
	if (!start_at || !end_at || *start_at >= *end_at) throw MeetingRefusal(400, "予約は1分以上にしてください");
	return {*start_at, *end_at};
}

void link_reservation(persistence::SqlSession& session, std::string_view meeting_id,
	std::string_view reservation_id) {
	session.run("INSERT INTO meeting_facility_reservation(meeting_id,reservation_id) VALUES(?,?) "
		"ON CONFLICT(meeting_id) DO UPDATE SET reservation_id=excluded.reservation_id", {meeting_id, reservation_id});
}

}

std::optional<std::string> find_linked_reservation(persistence::SqlSession& session, std::string_view meeting_id) {
	const std::optional<persistence::Row> row = session.get(
		"SELECT reservation_id FROM meeting_facility_reservation WHERE meeting_id=?", {meeting_id});
	if (!row) return std::nullopt;
	return row->text("reservation_id");
}

void release_facility(persistence::SqlSession& session, std::string_view meeting_id, std::int64_t now_ms) {
	const std::optional<std::string> id = find_linked_reservation(session, meeting_id);
	if (!id) return;
	std::optional<reservation::Reservation> linked = reservation::find_reservation(session, *id);
	if (!linked || linked->is_cancelled()) return;
	linked->state = reservation::kCancelled;
	linked->updated_at = now_ms;
	reservation::save_reservation(session, *linked);
}

void reserve_facility(persistence::SqlSession& session, const Meeting& meeting, const MeetingSlot& slot,
	const MeetingActor& actor, std::int64_t now_ms) {
	const std::vector<MeetingVenue> venues = meeting.venues();
	const MeetingVenue* const venue = find_venue(venues, slot.venue);
	if (!venue || !venue->facility_id) return release_facility(session, meeting.id, now_ms);
	if (!actor.user_id()) throw MeetingRefusal(401, "施設の予約にはログインしてください");
	const std::string& facility_id = *venue->facility_id;
	const std::optional<facility::CachedFacility> facility = facility::find_cached_facility(session, facility_id);
	if (!facility) throw MeetingRefusal(409, "施設一覧を更新して会場を選び直してください");
	const reservation::TimeSpan time = reservation_time(slot);
	const std::string previous = find_linked_reservation(session, meeting.id).value_or("");
	if (!facility->allows_overlap && reservation::has_conflict(session, facility_id, time, previous)) {
		throw MeetingRefusal(409, "その施設は既に予約されています");
	}
	release_facility(session, meeting.id, now_ms);
	const reservation::Reservation reserved = reservation::insert_reservation(session, facility_id,
		*actor.user_id(), time, meeting.title, now_ms);
	booking_access::save_audience(session, BookingResource::Reservation, reserved.id,
		booking_access::read_audience(session, BookingResource::Meeting, meeting.id));
	link_reservation(session, meeting.id, reserved.id);
}

}
