#pragma once
// Connecting a Google account to a signed-in Cernere user (MeetOAuth; meet.md §2.2–§2.4). It never signs anybody in.
#include <memory>
#include <string>
#include <string_view>

#include "http/http_call.hpp"
#include "meet/authorization_target.hpp"
#include "meet/google_account.hpp"
#include "meet/google_tokens.hpp"
#include "meet/meet_caller.hpp"
#include "meet/meet_config.hpp"
#include "meet/meet_operation.hpp"
#include "meet/oauth_state_store.hpp"
#include "persistence/sql_session.hpp"
#include "portus/http.hpp"
#include "portus/json.hpp"

namespace aedilis::meet {

// Every function throws MeetingRefusal, persistence::DatabaseError and what operation.assert_current throws.
// Thread-safety: thread-safe, if the objects it was given are.
class MeetOAuth {
public:
	// No pointer may be null.
	MeetOAuth(std::shared_ptr<persistence::SqlSession> database, MeetConfig config,
		std::shared_ptr<GoogleTokens> tokens, http::HttpCall call_google);

	// Start on our own page. Returns Google's address for the browser and adds a cookie that binds the attempt to it.
	// return_path is the page to go back to.
	[[nodiscard]] std::string begin(const MeetCaller& caller, GoogleRole role, std::string_view return_path,
		portus::HeaderList& reply_headers) const;

	// Google has sent the browser to our callback. Returns the page to show next.
	[[nodiscard]] std::string complete(const MeetCaller& caller, const portus::RequestContext& ctx,
		portus::HeaderList& reply_headers) const;

	// Start at GLab, which gets the code at redirect_uri. There is no cookie of ours in that browser: the attempt
	// belongs to the Cernere user who started it, and only complete_at_glab by the same user finishes it.
	[[nodiscard]] std::string begin_at_glab(const MeetCaller& caller, const AuthorizationTarget& target,
		std::string_view redirect_uri, const MeetOperation& operation) const;

	// GLab has got state and code from Google. Returns what the account was connected for.
	AuthorizationTarget complete_at_glab(const MeetCaller& caller, const portus::Json& state,
		const portus::Json& code, const MeetOperation& operation) const;

private:
	struct Start {
		std::string url;
		std::string state;
	};

	[[nodiscard]] Start start(const MeetCaller& caller, const AuthorizationTarget& target,
		const std::string& return_path, const std::string& redirect_uri, const MeetOperation& operation) const;
	// Whether the caller may connect an account for this. Asked at both ends, because memberships change.
	// not_allowed replaces the sentences of the 403 when it is not empty.
	void require_allowed(const MeetCaller& caller, const AuthorizationTarget& target,
		const std::string& not_allowed) const;
	void connect_account(const MeetCaller& caller, const OAuthAttempt& attempt, const std::string& code,
		const std::string& redirect_uri, const MeetOperation& operation) const;
	// The token to store for the account. Throws when it cannot take the place of the stored one.
	[[nodiscard]] portus::Json token_to_store(const std::string& user_id, const GoogleAccount& account,
		GoogleRole role) const;

	std::shared_ptr<persistence::SqlSession> database_;
	MeetConfig config_;
	std::shared_ptr<GoogleTokens> tokens_;
	http::HttpCall call_google_;
};

}
