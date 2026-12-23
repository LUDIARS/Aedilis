#include "support/meeting_rows.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>

#include "support/sql_values.hpp"

namespace aedilis::testing {

namespace {

using persistence::SqlValues;

// The row with this ID. The code under test has read it before, so a missing one is a mistake in the test.
template<class Item>
Item& row_of(std::vector<Item>& rows, const persistence::SqlValue& id) {
	for (Item& item : rows) {
		if (item.id == text_of(id)) return item;
	}
	throw std::logic_error("no row " + text_of(id));
}

std::uint64_t insert_identity(MeetingRows& rows, const SqlValues& values) {
	rows.identities.push_back({.id = text_of(values.at(0)), .user_id = optional_text_of(values.at(1))});
	return 1;
}

std::uint64_t link_identity(MeetingRows& rows, const SqlValues& values) {
	row_of(rows.identities, values.at(1)).user_id = optional_text_of(values.at(0));
	return 1;
}

std::uint64_t set_notices(MeetingRows& rows, const SqlValues& values) {
	std::uint64_t changed = 0;
	for (meetings::MeetingIdentity& identity : rows.identities) {
		if (identity.user_id != text_of(values.at(1))) continue;
		identity.wants_notices = number_of(values.at(0)) == 1;
		++changed;
	}
	return changed;
}

std::uint64_t delete_expired_devices(MeetingRows& rows, const SqlValues& values) {
	return std::erase_if(rows.devices,
		[&](const StoredDevice& device) { return device.expires_at <= number_of(values.at(0)); });
}

std::uint64_t insert_device(MeetingRows& rows, const SqlValues& values) {
	rows.devices.push_back({text_of(values.at(0)), text_of(values.at(1)), text_of(values.at(2)), text_of(values.at(3)),
		number_of(values.at(4))});
	return 1;
}

std::uint64_t delete_device(MeetingRows& rows, const SqlValues& values) {
	return std::erase_if(rows.devices, [&](const StoredDevice& device) { return device.id == text_of(values.at(0)); });
}

std::uint64_t delete_devices_of(MeetingRows& rows, const SqlValues& values) {
	return std::erase_if(rows.devices,
		[&](const StoredDevice& device) { return device.owner_id == text_of(values.at(0)); });
}

std::uint64_t rename_respondent(MeetingRows& rows, const SqlValues& values) {
	std::uint64_t changed = 0;
	for (StoredRespondent& item : rows.respondents) {
		if (item.owner_id != text_of(values.at(1))) continue;
		item.member.display_name = text_of(values.at(0));
		++changed;
	}
	return changed;
}

std::uint64_t insert_respondent(MeetingRows& rows, const SqlValues& values) {
	rows.respondents.push_back({.meeting_id = text_of(values.at(0)), .owner_id = text_of(values.at(4)),
		.member = {text_of(values.at(1)), text_of(values.at(2)), text_of(values.at(3))}});
	return 1;
}

std::uint64_t insert_meeting(MeetingRows& rows, const SqlValues& values) {
	StoredMeeting meeting;
	meeting.id = text_of(values.at(0));
	meeting.owner_id = text_of(values.at(1));
	meeting.title = text_of(values.at(2));
	meeting.description = text_of(values.at(3));
	meeting.organizer_name = text_of(values.at(4));
	meeting.is_online_allowed = number_of(values.at(5)) == 1;
	meeting.accepts_guests = number_of(values.at(6)) == 1;
	meeting.slots_json = text_of(values.at(7));
	meeting.venues_json = text_of(values.at(8));
	meeting.state = std::string(meetings::kMeetingOpen);
	meeting.revision = 1;
	meeting.updated_at = number_of(values.at(10));
	rows.meetings.push_back(std::move(meeting));
	return 1;
}

std::uint64_t replace_plan(MeetingRows& rows, const SqlValues& values) {
	StoredMeeting& meeting = row_of(rows.meetings, values.at(8));
	meeting.title = text_of(values.at(0));
	meeting.description = text_of(values.at(1));
	meeting.organizer_name = text_of(values.at(2));
	meeting.is_online_allowed = number_of(values.at(3)) == 1;
	meeting.accepts_guests = number_of(values.at(4)) == 1;
	meeting.slots_json = text_of(values.at(5));
	meeting.venues_json = text_of(values.at(6));
	meeting.state = std::string(meetings::kMeetingOpen);
	meeting.selected_slot.reset();
	++meeting.revision;
	meeting.updated_at = number_of(values.at(7));
	return 1;
}

std::uint64_t finalize(MeetingRows& rows, const SqlValues& values) {
	StoredMeeting& meeting = row_of(rows.meetings, values.at(2));
	meeting.state = std::string(meetings::kMeetingFinalized);
	meeting.selected_slot = text_of(values.at(0));
	++meeting.revision;
	meeting.updated_at = number_of(values.at(1));
	return 1;
}

std::uint64_t cancel(MeetingRows& rows, const SqlValues& values) {
	StoredMeeting& meeting = row_of(rows.meetings, values.at(1));
	meeting.state = std::string(meetings::kMeetingCancelled);
	meeting.selected_slot.reset();
	++meeting.revision;
	meeting.updated_at = number_of(values.at(0));
	return 1;
}

std::uint64_t insert_response(MeetingRows& rows, const SqlValues& values) {
	StoredResponse response;
	response.id = text_of(values.at(0));
	response.meeting_id = text_of(values.at(1));
	response.owner_id = text_of(values.at(2));
	response.name = text_of(values.at(3));
	response.comment = text_of(values.at(4));
	response.topic = text_of(values.at(5));
	response.answers_json = text_of(values.at(6));
	response.is_online_by_default = number_of(values.at(7)) == 1;
	response.online_json = text_of(values.at(8));
	response.revision = 1;
	rows.responses.push_back(std::move(response));
	return 1;
}

std::uint64_t replace_response(MeetingRows& rows, const SqlValues& values) {
	StoredResponse& response = row_of(rows.responses, values.at(6));
	response.name = text_of(values.at(0));
	response.comment = text_of(values.at(1));
	response.topic = text_of(values.at(2));
	response.answers_json = text_of(values.at(3));
	response.is_online_by_default = number_of(values.at(4)) == 1;
	response.online_json = text_of(values.at(5));
	++response.revision;
	return 1;
}

std::uint64_t replace_choices(MeetingRows& rows, const SqlValues& values) {
	StoredResponse& response = row_of(rows.responses, values.at(2));
	response.answers_json = text_of(values.at(0));
	response.online_json = text_of(values.at(1));
	++response.revision;
	return 1;
}

std::uint64_t delete_response(MeetingRows& rows, const SqlValues& values) {
	return std::erase_if(rows.responses,
		[&](const StoredResponse& response) { return response.id == text_of(values.at(0)); });
}

std::uint64_t insert_notice(MeetingRows& rows, const SqlValues& values) {
	StoredNotice notice;
	notice.id = text_of(values.at(0));
	notice.meeting_id = text_of(values.at(1));
	notice.recipient_id = text_of(values.at(2));
	notice.event = text_of(values.at(3));
	notice.due_at = number_of(values.at(4));
	rows.notices.push_back(std::move(notice));
	return 1;
}

std::uint64_t lease_notice(MeetingRows& rows, const SqlValues& values) {
	StoredNotice& notice = row_of(rows.notices, values.at(1));
	if (notice.status != "pending" || notice.due_at > number_of(values.at(2))) return 0;
	notice.due_at = number_of(values.at(0));
	return 1;
}

std::uint64_t mark_sent(MeetingRows& rows, const SqlValues& values) {
	StoredNotice& notice = row_of(rows.notices, values.at(1));
	notice.status = "sent";
	notice.message_id = text_of(values.at(0));
	notice.last_error.reset();
	return 1;
}

std::uint64_t mark_skipped(MeetingRows& rows, const SqlValues& values) {
	row_of(rows.notices, values.at(0)).status = "skipped";
	return 1;
}

std::uint64_t mark_failed(MeetingRows& rows, const SqlValues& values) {
	StoredNotice& notice = row_of(rows.notices, values.at(4));
	notice.attempts = number_of(values.at(0));
	notice.status = text_of(values.at(1));
	notice.due_at = number_of(values.at(2));
	notice.last_error = text_of(values.at(3));
	return 1;
}

std::uint64_t retry_notices(MeetingRows& rows, const SqlValues& values) {
	std::uint64_t changed = 0;
	for (StoredNotice& notice : rows.notices) {
		const bool is_wanted = std::ranges::any_of(rows.identities, [&](const meetings::MeetingIdentity& identity) {
			return identity.id == notice.recipient_id && identity.user_id == text_of(values.at(1))
				&& identity.wants_notices;
		});
		if (notice.status != "failed" || !is_wanted) continue;
		notice.status = "pending";
		notice.attempts = 0;
		notice.due_at = number_of(values.at(0));
		notice.last_error.reset();
		++changed;
	}
	return changed;
}

std::uint64_t insert_snapshot(MeetingRows& rows, const SqlValues& values) {
	if (!rows.snapshots.emplace(text_of(values.at(0)), text_of(values.at(1))).second) {
		throw std::logic_error("the meeting has a snapshot already");
	}
	return 1;
}

std::uint64_t link_reservation(MeetingRows& rows, const SqlValues& values) {
	rows.reservations[text_of(values.at(0))] = text_of(values.at(1));
	return 1;
}

struct Command {
	std::string_view start;
	std::uint64_t (*run)(MeetingRows& rows, const SqlValues& values);
};

constexpr std::array<Command, 25> kCommands = {{
	{"INSERT INTO meeting_identity(id,user_id,created_at)", &insert_identity},
	{"UPDATE meeting_identity SET user_id = ? WHERE id = ?", &link_identity},
	{"UPDATE meeting_identity SET notify=? WHERE user_id=?", &set_notices},
	{"DELETE FROM meeting_device WHERE expires_at<=?", &delete_expired_devices},
	{"INSERT INTO meeting_device(id,owner_id,salt,digest,expires_at)", &insert_device},
	{"DELETE FROM meeting_device WHERE id=?", &delete_device},
	{"DELETE FROM meeting_device WHERE owner_id = ?", &delete_devices_of},
	{"UPDATE meeting_discord_respondent SET display_name=? WHERE owner_id=?", &rename_respondent},
	{"INSERT INTO meeting_discord_respondent(meeting_id,discord_user_id,guild_id,display_name,owner_id)",
		&insert_respondent},
	{"INSERT INTO meeting_poll(id,owner_id,title,description,organizer_name,online_allowed,guest_responses,slots_json,"
		"venues_json,created_at,updated_at)", &insert_meeting},
	{"UPDATE meeting_poll SET title=?,", &replace_plan},
	{"UPDATE meeting_poll SET state='finalized',", &finalize},
	{"UPDATE meeting_poll SET state='cancelled',", &cancel},
	{"INSERT INTO meeting_response(id,meeting_id,owner_id,name,comment,topic,answers_json,default_online,online_json)",
		&insert_response},
	{"UPDATE meeting_response SET name=?,", &replace_response},
	{"UPDATE meeting_response SET answers_json = ?,", &replace_choices},
	{"DELETE FROM meeting_response WHERE id=?", &delete_response},
	{"INSERT INTO meeting_outbox(id,meeting_id,recipient_id,event,due_at,created_at)", &insert_notice},
	{"UPDATE meeting_outbox SET due_at=? WHERE id=? AND status='pending' AND due_at<=?", &lease_notice},
	{"UPDATE meeting_outbox SET status='sent',", &mark_sent},
	{"UPDATE meeting_outbox SET status='skipped' WHERE id=?", &mark_skipped},
	{"UPDATE meeting_outbox SET attempts=?,status=?,due_at=?,last_error=? WHERE id=?", &mark_failed},
	{"UPDATE meeting_outbox SET status='pending',attempts=0,due_at=?,last_error=NULL ", &retry_notices},
	{"INSERT INTO meeting_glab_handoff(meeting_id,snapshot_json)", &insert_snapshot},
	{"INSERT INTO meeting_facility_reservation(meeting_id,reservation_id)", &link_reservation},
}};

}

std::optional<std::uint64_t> run_meeting_command(MeetingRows& rows, std::string_view sql, const SqlValues& values) {
	const auto known =
		std::ranges::find_if(kCommands, [sql](const Command& command) { return sql.starts_with(command.start); });
	if (known == kCommands.end()) return std::nullopt;
	return known->run(rows, values);
}

}
