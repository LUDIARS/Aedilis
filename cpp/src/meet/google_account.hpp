#pragma once
// What Google says about the person who came back with a code (the two calls in MeetOAuth.bind; meet.md §4.2 G1, G2,
// §7.8).
#include <string>

#include "http/http_call.hpp"
#include "meet/meet_config.hpp"
#include "meet/meet_operation.hpp"

namespace aedilis::meet {

struct AuthorizationCode {
	std::string code;
	std::string verifier;		// of PKCE
	std::string redirect_uri;	// the one the code was sent to
};

// The tokens in it must never reach a log or a response.
struct GoogleAccount {
	std::string access_token;
	std::string refresh_token;	// "" when Google did not send one
	std::string expires_at;		// ISO 8601
	std::string scope;			// separated by spaces, "" when Google did not name it
	std::string subject;		// Google's ID of the account
	std::string email;			// confirmed by Google
	bool is_workspace = false;	// an organization manages the account

	// Whether spaces may be made and set up with its tokens.
	[[nodiscard]] bool can_host_spaces() const;
};

// Redeem the code and ask whose account it is. This never signs anybody in. Throws MeetingRefusal, what
// operation.assert_current throws, and std::out_of_range for a token that lives beyond every date.
[[nodiscard]] GoogleAccount redeem_code(const http::HttpCall& call, const MeetConfig& config,
	const AuthorizationCode& code, const MeetOperation& operation);

}
