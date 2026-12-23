#pragma once
// meeting_identity: the owners of meetings and answers (meetings-session.md §3.2 I1–I3, D3).
// Every function throws persistence::DatabaseError.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "meetings/meeting_actor.hpp"
#include "persistence/sql_session.hpp"

namespace aedilis::meetings {

// The identities linked to a Cernere user, the oldest first.
[[nodiscard]] std::vector<MeetingIdentity> list_identities_of(persistence::SqlSession& session,
	std::string_view user_id);

[[nodiscard]] std::optional<MeetingIdentity> find_identity(persistence::SqlSession& session, std::string_view id);

// Store a new identity without notices. user_id is nullopt for a guest.
[[nodiscard]] MeetingIdentity insert_identity(persistence::SqlSession& session, std::optional<std::string> user_id,
	std::int64_t now_ms);

// Give the identity, with everything it owns, to a Cernere user.
void link_identity(persistence::SqlSession& session, std::string_view id, std::string_view user_id);

// Notices for every identity of the user.
void set_notices(persistence::SqlSession& session, std::string_view user_id, bool wants_notices);

}
