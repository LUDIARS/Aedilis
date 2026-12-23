#pragma once
// meeting_outbox after a notice has been queued: its delivery, and what the user sees of it (meetings-session.md §3.2
// O1–O7, N2, N3). Every function throws persistence::DatabaseError.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "persistence/sql_session.hpp"
#include "portus/json.hpp"

namespace aedilis::meetings {

struct Notice {
	std::string id;
	std::string meeting_id;
	std::string recipient_id;	// a meeting identity
	std::string event;
	std::int64_t attempts = 0;	// deliveries that have failed
};

// Pending notices whose time has come, the earliest first, at most 5.
[[nodiscard]] std::vector<Notice> list_due_notices(persistence::SqlSession& session, std::int64_t now_ms);

// Keep the notice from others until lease_end_ms. False when somebody else has taken it. A notice whose delivery
// breaks off is due again when its lease ends.
[[nodiscard]] bool lease_notice(persistence::SqlSession& session, std::string_view id, std::int64_t now_ms,
	std::int64_t lease_end_ms);

// The user to tell, or nullopt when the notice must not be sent any more: the recipient has turned notices off, or
// the meeting is not public and the recipient is not its organizer. Nothing here proves that somebody is still in
// the group that may see the meeting.
[[nodiscard]] std::optional<std::string> notice_receiver(persistence::SqlSession& session, const Notice& notice);

void mark_sent(persistence::SqlSession& session, std::string_view id, std::string_view message_id);
void mark_skipped(persistence::SqlSession& session, std::string_view id);

struct FailedDelivery {
	std::int64_t attempts = 0;
	bool is_final = false;		// no further attempt
	std::int64_t due_at = 0;	// of the next one
	std::string error;			// the kind of the failure; shown to the user
};

void mark_failed(persistence::SqlSession& session, std::string_view id, const FailedDelivery& failure);

// The user's latest 20 notices: {id, event, status, attempts, error}.
[[nodiscard]] std::vector<portus::Json> list_notices_of(persistence::SqlSession& session, std::string_view user_id);

// Make the user's failed notices due again, as if they had never been tried.
void retry_notices_of(persistence::SqlSession& session, std::string_view user_id, std::int64_t now_ms);

}
