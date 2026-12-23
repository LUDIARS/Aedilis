#pragma once
// A meeting straight on the in-memory tables, without HTTP: its organizer "host" wants notices.
#include <cstdint>
#include <string>
#include <utility>

#include "meetings/meeting_changes.hpp"
#include "meetings/meeting_input.hpp"
#include "meetings/meeting_view.hpp"
#include "meetings/response_changes.hpp"
#include "meetings/response_input.hpp"
#include "support/meeting_samples.hpp"
#include "support/meeting_tables.hpp"

namespace aedilis::testing {

inline constexpr std::int64_t kMeetingTime = 1'800'000'000'000;	// the time of every change

class MeetingCase {
public:
	// accepts_guests is the default because most people here have no login.
	explicit MeetingCase(const portus::Json& body = meeting_body(),
		booking_access::Visibility visibility = booking_access::Visibility::Public, bool accepts_guests = true) {
		tables.rows.identities = {
			{.id = "host", .user_id = "cernere-host", .wants_notices = true},
			{.id = "participant"},
			{.id = "stranger"},
		};
		tables.booking.rows.facilities["room"] = {{"Meeting room", false}, "local", "{}"};
		meetings::MeetingInput input = meetings::read_meeting_input(body);
		input.accepts_guests = accepts_guests;
		id = meetings::create_meeting(tables, input, audience_of(visibility), host, kMeetingTime);
	}

	void change(const portus::Json& body, std::int64_t revision, const meetings::MeetingActor& actor) {
		tables.transact([&](persistence::SqlSession& session) {
			meetings::change_meeting(session, id, meetings::read_meeting_input(body),
				audience_of(booking_access::Visibility::Public), revision, actor, kMeetingTime);
		});
	}

	void finalize(std::string_view slot_id, std::int64_t revision, const meetings::MeetingActor& actor) {
		tables.transact([&](persistence::SqlSession& session) {
			meetings::finalize_meeting(session, id, slot_id, revision, actor, kMeetingTime);
		});
	}

	void cancel(std::int64_t revision, const meetings::MeetingActor& actor) {
		tables.transact([&](persistence::SqlSession& session) {
			meetings::cancel_meeting(session, id, revision, actor, kMeetingTime);
		});
	}

	// The answer of body to version meeting_revision of the meeting.
	void add_answer(const meetings::MeetingActor& actor, const portus::Json& body = answer_body(),
		std::int64_t meeting_revision = 1) {
		tables.transact([&](persistence::SqlSession& session) {
			meetings::add_response(session, id, read_answer(body), meeting_revision, actor, kMeetingTime);
		});
	}

	void change_answer(const meetings::MeetingActor& actor, std::int64_t revision,
		const portus::Json& body = answer_body()) {
		const meetings::ResponseVersion response{tables.response().id, revision};
		tables.transact([&](persistence::SqlSession& session) {
			meetings::change_response(session, id, response, read_answer(body), 1, actor, kMeetingTime);
		});
	}

	void delete_answer(const meetings::MeetingActor& actor, std::int64_t revision) {
		const meetings::ResponseVersion response{tables.response().id, revision};
		tables.transact([&](persistence::SqlSession& session) {
			meetings::delete_response(session, id, response, actor, kMeetingTime);
		});
	}

	[[nodiscard]] portus::Json view(const meetings::MeetingActor& actor) {
		return meetings::meeting_view(tables, id, actor);
	}

	MeetingTables tables;
	const meetings::MeetingActor host = user_actor("host", "cernere-host");
	const meetings::MeetingActor participant = guest_actor("participant");
	const meetings::MeetingActor stranger = guest_actor("stranger");
	std::string id;

private:
	[[nodiscard]] meetings::ResponseInput read_answer(const portus::Json& body) const {
		return meetings::read_response_input(body, tables.meeting().slots());
	}
};

}
