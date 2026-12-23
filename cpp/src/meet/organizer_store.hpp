#pragma once
// meet_organizer and meet_group_organizer: whose Google accounts host the spaces (organizers.ts; meet.md §3.2 S1–S3,
// S8, S9). One account hosts for Aedilis, and an organization can have its own. Every function throws
// persistence::DatabaseError.
#include <cstdint>
#include <optional>
#include <string>

#include "persistence/sql_session.hpp"

namespace aedilis::meet {

// The user ID of the host for Aedilis.
[[nodiscard]] std::optional<std::string> find_main_organizer(persistence::SqlSession& session);
// The user ID of the organization's own host.
[[nodiscard]] std::optional<std::string> find_organization_organizer(persistence::SqlSession& session,
	const std::string& organization_id);
// Whether the user hosts for Aedilis or for any organization.
[[nodiscard]] bool is_any_organizer(persistence::SqlSession& session, const std::string& user_id);

// Both replace the host before.
void save_main_organizer(persistence::SqlSession& session, const std::string& user_id);
void save_organization_organizer(persistence::SqlSession& session, const std::string& organization_id,
	const std::string& user_id, std::int64_t now_ms);

// The organization's host if there is an organization with one, otherwise the host for Aedilis.
[[nodiscard]] std::optional<std::string> choose_organizer(persistence::SqlSession& session,
	const std::optional<std::string>& organization_id);
// choose_organizer for a meeting: the organization it is booked for counts.
[[nodiscard]] std::optional<std::string> choose_meeting_organizer(persistence::SqlSession& session,
	const std::string& meeting_id);

}
