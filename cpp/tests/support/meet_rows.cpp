#include "support/meet_rows.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "persistence/db_error.hpp"
#include "support/sql_values.hpp"

namespace aedilis::testing {

namespace {

using meet::SpaceKind;
using meet::SpaceOwner;
using persistence::SqlValues;

using Rows = std::vector<persistence::Row>;

Rows user_row(const std::optional<std::string>& user_id) {
	return user_id ? one_row({"user_id"}, {*user_id}) : Rows();
}

Rows organizer_of(const MeetRows& rows, const std::string& organization) {
	const auto found = rows.organizers.find(organization);
	return found == rows.organizers.end() ? Rows() : user_row(found->second);
}

Rows organizer_with(const MeetRows& rows, const std::string& user_id) {
	const bool is_organizer =
		std::ranges::any_of(rows.organizers, [&user_id](const auto& item) { return item.second == user_id; });
	return is_organizer ? user_row(user_id) : Rows();
}

Rows take_attempt(MeetRows& rows, const SqlValues& values) {
	const auto found = std::ranges::find_if(rows.attempts, [&values](const StoredAttempt& attempt) {
		return attempt.state_digest == text_of(values.at(0)) && attempt.user_id == text_of(values.at(1))
			&& attempt.expires_at > number_of(values.at(2));
	});
	if (found == rows.attempts.end()) return {};
	const StoredAttempt taken = *found;
	rows.attempts.erase(found);
	return one_row({"user_id", "mode", "verifier", "return_path"},
		{taken.user_id, taken.target, taken.verifier, taken.return_path});
}

// The key of a statement on one space: the last values.
SpaceOwner owner_of(std::string_view sql, const SqlValues& values) {
	const bool is_event = sql.contains("meet_external_space");
	if (is_event && text_of(values.at(values.size() - 2)) != "glab-event") throw std::logic_error("another source");
	return {is_event ? SpaceKind::GlabEvent : SpaceKind::Meeting, text_of(values.back())};
}

Rows space_row(const MeetRows& rows, const SpaceOwner& owner) {
	const auto found = rows.spaces.find(owner);
	if (found == rows.spaces.end()) return {};
	const meet::StoredSpace& space = found->second;
	return one_row({"organizer_id", "creator_id", "space_name", "meeting_uri", "status"},
		{space.organizer_id, space.creator_id, optional_cell(space.name), optional_cell(space.uri), space.status});
}

Rows meeting_space_with(const MeetRows& rows, const std::string& user_id) {
	for (const auto& [owner, space] : rows.spaces) {
		if (owner.kind != SpaceKind::Meeting) continue;
		if (space.creator_id == user_id || space.organizer_id == user_id) return one_row({"meeting_id"}, {owner.id});
	}
	return {};
}

std::uint64_t delete_attempts(MeetRows& rows, const SqlValues& values) {
	return std::erase_if(rows.attempts, [&values](const StoredAttempt& attempt) {
		return attempt.expires_at < number_of(values.at(0)) || attempt.user_id == text_of(values.at(1));
	});
}

std::uint64_t insert_attempt(MeetRows& rows, const SqlValues& values) {
	StoredAttempt attempt;
	attempt.state_digest = text_of(values.at(0));
	attempt.user_id = text_of(values.at(1));
	attempt.target = text_of(values.at(2));
	attempt.verifier = text_of(values.at(3));
	attempt.expires_at = number_of(values.at(4));
	attempt.return_path = text_of(values.at(5));
	rows.attempts.push_back(std::move(attempt));
	return 1;
}

std::uint64_t insert_space(MeetRows& rows, const SpaceOwner& owner, const SqlValues& values) {
	const meet::StoredSpace space{text_of(values.at(0)), text_of(values.at(1)), std::nullopt, std::nullopt,
		text_of(values.at(2))};
	if (!rows.spaces.emplace(owner, space).second) throw persistence::DatabaseError("23505");
	return 1;
}

std::uint64_t update_space(MeetRows& rows, const SpaceOwner& owner, std::string_view sql, const SqlValues& values) {
	meet::StoredSpace& space = rows.spaces.at(owner);
	if (sql.contains("space_name=?")) {
		space.name = text_of(values.at(0));
		space.uri = text_of(values.at(1));
		space.status = text_of(values.at(2));
	} else {
		space.status = text_of(values.at(0));
	}
	return 1;
}

}

std::optional<Rows> run_meet_query(MeetRows& rows, std::string_view sql, const SqlValues& values) {
	if (sql.starts_with("DELETE FROM meet_oauth_state")) return take_attempt(rows, values);
	if (sql.contains("FROM meet_organizer ")) return user_row(rows.main_organizer);
	if (sql.contains("FROM meet_group_organizer WHERE user_id=?")) return organizer_with(rows, text_of(values.at(0)));
	if (sql.contains("FROM meet_group_organizer ")) return organizer_of(rows, text_of(values.at(0)));
	if (sql.contains("FROM meeting_meet WHERE creator_id=?")) return meeting_space_with(rows, text_of(values.at(0)));
	if (sql.contains("FROM meeting_meet ") || sql.contains("FROM meet_external_space ")) {
		return space_row(rows, owner_of(sql, values));
	}
	return std::nullopt;
}

std::optional<std::uint64_t> run_meet_command(MeetRows& rows, std::string_view sql, const SqlValues& values) {
	if (sql.starts_with("DELETE FROM meet_oauth_state")) return delete_attempts(rows, values);
	if (sql.starts_with("INSERT INTO meet_oauth_state")) return insert_attempt(rows, values);
	if (sql.starts_with("INSERT INTO meet_organizer")) {
		rows.main_organizer = text_of(values.at(0));
		return 1;
	}
	if (sql.starts_with("INSERT INTO meet_group_organizer")) {
		rows.organizers[text_of(values.at(0))] = text_of(values.at(1));
		return 1;
	}
	const bool is_space = sql.contains("meeting_meet") || sql.contains("meet_external_space");
	if (is_space && sql.starts_with("INSERT")) return insert_space(rows, owner_of(sql, values), values);
	if (is_space && sql.starts_with("UPDATE")) return update_space(rows, owner_of(sql, values), sql, values);
	return std::nullopt;
}

}
