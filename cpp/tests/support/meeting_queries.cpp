#include "support/meeting_rows.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <utility>

#include "support/sql_values.hpp"

namespace aedilis::testing {

namespace {

using persistence::Cell;
using persistence::ColumnNames;
using persistence::Row;
using persistence::SqlValues;

using Rows = std::vector<Row>;
using Names = std::shared_ptr<const ColumnNames>;

std::int64_t flag(bool is_set) {
	return is_set ? 1 : 0;
}

const meetings::MeetingIdentity* identity_of(const MeetingRows& rows, std::string_view id) {
	const auto found = std::ranges::find(rows.identities, id, &meetings::MeetingIdentity::id);
	return found == rows.identities.end() ? nullptr : &*found;
}

Row identity_row(const meetings::MeetingIdentity& identity) {
	static const Names kNames = std::make_shared<const ColumnNames>(ColumnNames{"id", "user_id", "notify"});
	return {kNames, {identity.id, optional_cell(identity.user_id), flag(identity.wants_notices)}};
}

Rows identities_of_user(const MeetingRows& rows, const SqlValues& values) {
	Rows found;
	for (const meetings::MeetingIdentity& identity : rows.identities) {
		if (identity.user_id == text_of(values.at(0))) found.push_back(identity_row(identity));
	}
	return found;
}

Rows identity_by_id(const MeetingRows& rows, const SqlValues& values) {
	const meetings::MeetingIdentity* const identity = identity_of(rows, text_of(values.at(0)));
	return identity ? Rows{identity_row(*identity)} : Rows();
}

Rows notified_user(const MeetingRows& rows, const SqlValues& values) {
	const meetings::MeetingIdentity* const identity = identity_of(rows, text_of(values.at(0)));
	if (!identity || !identity->wants_notices) return {};
	return one_row({"user_id"}, {optional_cell(identity->user_id)});
}

Rows device_by_id(const MeetingRows& rows, const SqlValues& values) {
	const auto found = std::ranges::find(rows.devices, text_of(values.at(0)), &StoredDevice::id);
	if (found == rows.devices.end() || found->expires_at <= number_of(values.at(1))) return {};
	return one_row({"owner_id", "salt", "digest"}, {found->owner_id, found->salt, found->digest});
}

Rows respondent_by_owner(const MeetingRows& rows, const SqlValues& values) {
	const auto found = std::ranges::find(rows.respondents, text_of(values.at(0)), &StoredRespondent::owner_id);
	return found == rows.respondents.end() ? Rows() : one_row({"meeting_id"}, {found->meeting_id});
}

Rows respondent_name(const MeetingRows& rows, const SqlValues& values) {
	for (const StoredRespondent& item : rows.respondents) {
		if (item.meeting_id == text_of(values.at(0)) && item.owner_id == text_of(values.at(1))) {
			return one_row({"display_name"}, {item.member.display_name});
		}
	}
	return {};
}

Rows respondent_by_member(const MeetingRows& rows, const SqlValues& values) {
	for (const StoredRespondent& item : rows.respondents) {
		if (item.meeting_id == text_of(values.at(0)) && item.member.guild_id == text_of(values.at(1))
			&& item.member.user_id == text_of(values.at(2))) {
			return one_row({"owner_id"}, {item.owner_id});
		}
	}
	return {};
}

Rows meeting_by_id(const MeetingRows& rows, const SqlValues& values) {
	const auto found = std::ranges::find(rows.meetings, text_of(values.at(0)), &StoredMeeting::id);
	if (found == rows.meetings.end()) return {};
	return one_row({"id", "owner_id", "title", "description", "organizer_name", "online_allowed", "guest_responses",
			"slots_json", "venues_json", "state", "selected_slot", "revision"},
		{found->id, found->owner_id, found->title, found->description, found->organizer_name,
			flag(found->is_online_allowed), flag(found->accepts_guests), found->slots_json, found->venues_json,
			found->state, optional_cell(found->selected_slot), found->revision});
}

std::vector<StoredMeeting> latest_first(std::vector<StoredMeeting> meetings, std::size_t limit) {
	std::ranges::stable_sort(meetings, std::ranges::greater(), &StoredMeeting::updated_at);
	if (meetings.size() > limit) meetings.resize(limit);
	return meetings;
}

Rows meetings_of_identity(const MeetingRows& rows, const SqlValues& values) {
	static const Names kNames = std::make_shared<const ColumnNames>(ColumnNames{"id", "title", "state", "updated_at"});
	std::vector<StoredMeeting> found = rows.meetings;
	std::erase_if(found, [&](const StoredMeeting& meeting) {
		const std::string identity = text_of(values.at(0));
		return meeting.owner_id != identity
			&& std::ranges::none_of(rows.responses, [&](const StoredResponse& response) {
				return response.meeting_id == meeting.id && response.owner_id == identity;
			});
	});
	Rows out;
	for (const StoredMeeting& meeting : latest_first(std::move(found), 100)) {
		out.emplace_back(kNames, std::vector<Cell>{meeting.id, meeting.title, meeting.state, meeting.updated_at});
	}
	return out;
}

Rows recent_meetings(const MeetingRows& rows, const SqlValues&) {
	static const Names kNames = std::make_shared<const ColumnNames>(ColumnNames{"id", "owner_id"});
	Rows out;
	for (const StoredMeeting& meeting : latest_first(rows.meetings, 200)) {
		out.emplace_back(kNames, std::vector<Cell>{meeting.id, meeting.owner_id});
	}
	return out;
}

Row response_row(const StoredResponse& response) {
	static const Names kNames = std::make_shared<const ColumnNames>(ColumnNames{"id", "meeting_id", "owner_id", "name",
		"comment", "topic", "answers_json", "default_online", "online_json", "revision"});
	return {kNames, {response.id, response.meeting_id, response.owner_id, response.name, response.comment,
		response.topic, response.answers_json, flag(response.is_online_by_default), response.online_json,
		response.revision}};
}

Rows responses_of_meeting(const MeetingRows& rows, const SqlValues& values) {
	std::vector<StoredResponse> found = rows.responses;
	std::erase_if(found, [&](const StoredResponse& response) { return response.meeting_id != text_of(values.at(0)); });
	std::ranges::sort(found, {}, &StoredResponse::id);
	Rows out;
	for (const StoredResponse& response : found) out.push_back(response_row(response));
	return out;
}

Rows response_by_id(const MeetingRows& rows, const SqlValues& values) {
	for (const StoredResponse& response : rows.responses) {
		if (response.id == text_of(values.at(0)) && response.meeting_id == text_of(values.at(1))) {
			return {response_row(response)};
		}
	}
	return {};
}

Rows organizer_of_meeting(const MeetingRows& rows, const SqlValues& values) {
	const auto meeting = std::ranges::find(rows.meetings, text_of(values.at(0)), &StoredMeeting::id);
	if (meeting == rows.meetings.end()) return {};
	const meetings::MeetingIdentity* const owner = identity_of(rows, meeting->owner_id);
	return owner ? one_row({"user_id"}, {optional_cell(owner->user_id)}) : Rows();
}

Rows due_notices(const MeetingRows& rows, const SqlValues& values) {
	static const Names kNames = std::make_shared<const ColumnNames>(ColumnNames{"id", "meeting_id", "recipient_id",
		"event", "attempts"});
	std::vector<StoredNotice> found = rows.notices;
	std::erase_if(found, [&](const StoredNotice& notice) {
		return notice.status != "pending" || notice.due_at > number_of(values.at(0));
	});
	std::ranges::stable_sort(found, {}, &StoredNotice::due_at);
	constexpr std::size_t kLimit = 5;
	if (found.size() > kLimit) found.resize(kLimit);
	Rows out;
	for (const StoredNotice& notice : found) {
		out.emplace_back(kNames, std::vector<Cell>{notice.id, notice.meeting_id, notice.recipient_id, notice.event,
			notice.attempts});
	}
	return out;
}

Rows notices_of_user(const MeetingRows& rows, const SqlValues& values) {
	static const Names kNames = std::make_shared<const ColumnNames>(ColumnNames{"id", "event", "status", "attempts",
		"error"});
	Rows out;
	for (auto notice = rows.notices.rbegin(); notice != rows.notices.rend() && out.size() < 20; ++notice) {
		const meetings::MeetingIdentity* const recipient = identity_of(rows, notice->recipient_id);
		if (!recipient || recipient->user_id != text_of(values.at(0))) continue;
		out.emplace_back(kNames, std::vector<Cell>{notice->id, notice->event, notice->status, notice->attempts,
			optional_cell(notice->last_error)});
	}
	return out;
}

Rows snapshot_of_meeting(const MeetingRows& rows, const SqlValues& values) {
	const auto found = rows.snapshots.find(text_of(values.at(0)));
	return found == rows.snapshots.end() ? Rows() : one_row({"snapshot_json"}, {found->second});
}

Rows reservation_of_meeting(const MeetingRows& rows, const SqlValues& values) {
	const auto found = rows.reservations.find(text_of(values.at(0)));
	return found == rows.reservations.end() ? Rows() : one_row({"reservation_id"}, {found->second});
}

struct Query {
	std::string_view start;
	Rows (*answer)(const MeetingRows& rows, const SqlValues& values);
};

constexpr std::array<Query, 17> kQueries = {{
	{"SELECT id, user_id, notify FROM meeting_identity WHERE user_id = ? ORDER BY created_at", &identities_of_user},
	{"SELECT id,user_id,notify FROM meeting_identity WHERE id=?", &identity_by_id},
	{"SELECT user_id FROM meeting_identity WHERE id=? AND notify=1", &notified_user},
	{"SELECT owner_id,salt,digest FROM meeting_device WHERE id=? AND expires_at>?", &device_by_id},
	{"SELECT meeting_id FROM meeting_discord_respondent WHERE owner_id=?", &respondent_by_owner},
	{"SELECT display_name FROM meeting_discord_respondent WHERE meeting_id=? AND owner_id=?", &respondent_name},
	{"SELECT owner_id FROM meeting_discord_respondent WHERE meeting_id=? AND guild_id=? AND discord_user_id=?",
		&respondent_by_member},
	{"SELECT * FROM meeting_poll WHERE id = ?", &meeting_by_id},
	{"SELECT DISTINCT p.id,p.title,p.state,p.updated_at FROM meeting_poll p ", &meetings_of_identity},
	{"SELECT id,owner_id FROM meeting_poll ORDER BY updated_at DESC LIMIT 200", &recent_meetings},
	{"SELECT * FROM meeting_response WHERE meeting_id = ? ORDER BY id", &responses_of_meeting},
	{"SELECT * FROM meeting_response WHERE id=? AND meeting_id=?", &response_by_id},
	{"SELECT i.user_id FROM meeting_poll p JOIN meeting_identity i ON i.id=p.owner_id WHERE p.id=?",
		&organizer_of_meeting},
	{"SELECT * FROM meeting_outbox WHERE status='pending' AND due_at<=? ORDER BY due_at LIMIT 5", &due_notices},
	{"SELECT o.id,o.event,o.status,o.attempts,o.last_error AS error FROM meeting_outbox o ", &notices_of_user},
	{"SELECT snapshot_json FROM meeting_glab_handoff WHERE meeting_id=?", &snapshot_of_meeting},
	{"SELECT reservation_id FROM meeting_facility_reservation WHERE meeting_id=?", &reservation_of_meeting},
}};

}

std::optional<std::vector<Row>> run_meeting_query(const MeetingRows& rows, std::string_view sql,
	const SqlValues& values) {
	const auto known = std::ranges::find_if(kQueries, [sql](const Query& query) { return sql.starts_with(query.start); });
	if (known == kQueries.end()) return std::nullopt;
	return known->answer(rows, values);
}

}
