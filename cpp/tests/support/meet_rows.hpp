#pragma once
// The rows behind managed Meet, in memory, and the statements of that code on them. Both functions return nullopt for
// a statement that is not about managed Meet.
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "meet/oauth_state_store.hpp"
#include "meet/space_store.hpp"
#include "persistence/row.hpp"
#include "persistence/sql_value.hpp"

namespace aedilis::testing {

struct StoredAttempt : meet::OAuthAttempt {
	std::string state_digest;
	std::int64_t expires_at = 0;
};

struct MeetRows {
	std::optional<std::string> main_organizer;
	std::map<std::string, std::string> organizers;	// by organization
	std::vector<StoredAttempt> attempts;
	std::map<meet::SpaceOwner, meet::StoredSpace> spaces;
};

// Taking an attempt is a query that removes it.
[[nodiscard]] std::optional<std::vector<persistence::Row>> run_meet_query(MeetRows& rows, std::string_view sql,
	const persistence::SqlValues& values);
[[nodiscard]] std::optional<std::uint64_t> run_meet_command(MeetRows& rows, std::string_view sql,
	const persistence::SqlValues& values);

}
