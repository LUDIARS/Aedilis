#pragma once
// The rows behind the meetings, in memory, and the statements of that code on them. Both functions return nullopt for
// a statement that is not about the meetings.
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "meetings/discord_respondent_store.hpp"
#include "meetings/meeting_actor.hpp"
#include "meetings/meeting_store.hpp"
#include "meetings/notice_store.hpp"
#include "meetings/response_store.hpp"
#include "persistence/row.hpp"
#include "persistence/sql_value.hpp"

namespace aedilis::testing {

struct StoredMeeting : meetings::Meeting {
	std::int64_t updated_at = 0;
};

struct StoredResponse : meetings::MeetingResponse {
	std::string meeting_id;
};

struct StoredDevice {
	std::string id;
	std::string owner_id;
	std::string salt;
	std::string digest;
	std::int64_t expires_at = 0;
};

struct StoredRespondent {
	std::string meeting_id;
	std::string owner_id;
	meetings::DiscordMember member;
};

struct StoredNotice : meetings::Notice {
	std::string status = "pending";
	std::int64_t due_at = 0;
	std::optional<std::string> message_id;
	std::optional<std::string> last_error;
};

struct MeetingRows {
	std::vector<meetings::MeetingIdentity> identities;	// the oldest first
	std::vector<StoredDevice> devices;
	std::vector<StoredRespondent> respondents;
	std::vector<StoredMeeting> meetings;
	std::vector<StoredResponse> responses;
	std::vector<StoredNotice> notices;						// the oldest first
	std::map<std::string, std::string> reservations;		// the reservation linked to a meeting
	std::map<std::string, std::string> snapshots;			// what GLab got, by meeting
};

[[nodiscard]] std::optional<std::vector<persistence::Row>> run_meeting_query(const MeetingRows& rows,
	std::string_view sql, const persistence::SqlValues& values);
[[nodiscard]] std::optional<std::uint64_t> run_meeting_command(MeetingRows& rows, std::string_view sql,
	const persistence::SqlValues& values);

}
