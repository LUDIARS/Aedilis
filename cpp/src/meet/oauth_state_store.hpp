#pragma once
// meet_oauth_state: the Google authorizations that are under way (meet.md §3.2 S4–S6, §3.4). Every function throws
// persistence::DatabaseError.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "persistence/sql_session.hpp"

namespace aedilis::meet {

inline constexpr std::int64_t kOAuthStateMs = 600'000;

struct OAuthAttempt {
	std::string user_id;		// who started it; nobody else can finish it
	std::string target;			// encode_target
	std::string verifier;		// of PKCE
	std::string return_path;	// where it goes on, and so also where it may be finished
};

// Store the attempt under the state that Google will send back, of which only a digest is kept. It takes the place of
// the user's earlier attempt, and the attempts of everybody that have run out are removed.
void save_attempt(persistence::SqlSession& session, std::string_view state, const OAuthAttempt& attempt,
	std::int64_t now_ms);

// Remove the attempt and return it, so that a state works once. nullopt when there is none, when it has run out and
// when somebody else started it; in the last case it stays.
[[nodiscard]] std::optional<OAuthAttempt> take_attempt(persistence::SqlSession& session, std::string_view state,
	const std::string& user_id, std::int64_t now_ms);

}
