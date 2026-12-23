#pragma once
// user_display_cache: the last display name seen for a Cernere user (auth.md §3.2). Cernere stays the source of
// personal data; this copy only labels other users' reservations.
#include <cstdint>
#include <optional>
#include <string>

#include "persistence/sql_session.hpp"

namespace aedilis::persistence {

// Insert the name or replace the stored one. now_ms is stored as updated_at. Throws DatabaseError.
void upsert_user_display(SqlSession& session, const std::string& user_id, const std::string& name,
	std::int64_t now_ms);

// nullopt for a user who has not been seen. Throws DatabaseError.
[[nodiscard]] std::optional<std::string> find_user_display(SqlSession& session, const std::string& user_id);

}
