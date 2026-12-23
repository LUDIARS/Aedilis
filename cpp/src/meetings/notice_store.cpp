#include "meetings/notice_store.hpp"

#include "booking_access/audience_store.hpp"
#include "meetings/identity_store.hpp"

namespace aedilis::meetings {

namespace {

std::optional<std::string> organizer_user(persistence::SqlSession& session, const std::string& meeting_id) {
	const std::optional<persistence::Row> row = session.get(
		"SELECT i.user_id FROM meeting_poll p JOIN meeting_identity i ON i.id=p.owner_id WHERE p.id=?", {meeting_id});
	if (!row) return std::nullopt;
	return row->optional_text("user_id");
}

}

std::vector<Notice> list_due_notices(persistence::SqlSession& session, std::int64_t now_ms) {
	std::vector<Notice> notices;
	for (const persistence::Row& row : session.all(
			"SELECT * FROM meeting_outbox WHERE status='pending' AND due_at<=? ORDER BY due_at LIMIT 5", {now_ms})) {
		notices.push_back({row.text("id"), row.text("meeting_id"), row.text("recipient_id"), row.text("event"),
			row.integer("attempts")});
	}
	return notices;
}

bool lease_notice(persistence::SqlSession& session, std::string_view id, std::int64_t now_ms,
	std::int64_t lease_end_ms) {
	return session.run("UPDATE meeting_outbox SET due_at=? WHERE id=? AND status='pending' AND due_at<=?",
		{lease_end_ms, id, now_ms}) > 0;
}

std::optional<std::string> notice_receiver(persistence::SqlSession& session, const Notice& notice) {
	const std::optional<MeetingIdentity> recipient = find_identity(session, notice.recipient_id);
	if (!recipient || !recipient->user_id || !recipient->wants_notices) return std::nullopt;
	const booking_access::BookingAudience audience =
		booking_access::read_audience(session, booking_access::BookingResource::Meeting, notice.meeting_id);
	const bool is_public = audience.visibility == booking_access::Visibility::Public;
	if (!is_public && organizer_user(session, notice.meeting_id) != recipient->user_id) return std::nullopt;
	return recipient->user_id;
}

void mark_sent(persistence::SqlSession& session, std::string_view id, std::string_view message_id) {
	session.run("UPDATE meeting_outbox SET status='sent',message_id=?,last_error=NULL WHERE id=?", {message_id, id});
}

void mark_skipped(persistence::SqlSession& session, std::string_view id) {
	session.run("UPDATE meeting_outbox SET status='skipped' WHERE id=?", {id});
}

void mark_failed(persistence::SqlSession& session, std::string_view id, const FailedDelivery& failure) {
	session.run("UPDATE meeting_outbox SET attempts=?,status=?,due_at=?,last_error=? WHERE id=?",
		{failure.attempts, failure.is_final ? "failed" : "pending", failure.due_at, failure.error, id});
}

std::vector<portus::Json> list_notices_of(persistence::SqlSession& session, std::string_view user_id) {
	std::vector<portus::Json> notices;
	for (const persistence::Row& row : session.all(
			"SELECT o.id,o.event,o.status,o.attempts,o.last_error AS error FROM meeting_outbox o "
			"JOIN meeting_identity i ON i.id=o.recipient_id WHERE i.user_id=? ORDER BY o.created_at DESC LIMIT 20",
			{user_id})) {
		notices.push_back(row.to_json());
	}
	return notices;
}

void retry_notices_of(persistence::SqlSession& session, std::string_view user_id, std::int64_t now_ms) {
	session.run("UPDATE meeting_outbox SET status='pending',attempts=0,due_at=?,last_error=NULL "
		"WHERE status='failed' AND recipient_id IN (SELECT id FROM meeting_identity WHERE user_id=? AND notify=1)",
		{now_ms, user_id});
}

}
