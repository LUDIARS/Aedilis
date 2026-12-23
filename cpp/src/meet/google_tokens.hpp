#pragma once
// The Google tokens of people (MeetTokens; meet.md §4.3, §7.12). Cernere keeps them; Aedilis stores none.
#include <future>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

#include "cernere/project_requests.hpp"
#include "http/http_call.hpp"
#include "portus/json.hpp"

namespace aedilis::meet {

// A stored token is kept as the JSON that Cernere sent: accessToken, refreshToken, expiresAt, tokenType, scope and
// metadata {email, subject, emailVerified, meetOrganizer}. What else is in it goes back unchanged.

// The Google account the token belongs to, or "".
[[nodiscard]] const std::string& google_subject(const portus::Json& token);

// Every function throws MeetingRefusal. Thread-safety: thread-safe, if the functions it was given are.
class GoogleTokens {
public:
	// client_secret must never reach a log, a response or an exception message.
	GoogleTokens(cernere::ProjectRequest ask_cernere, http::HttpCall call_google, std::string client_id,
		std::string client_secret);

	// The token of the person, {} when there is none.
	[[nodiscard]] portus::Json get(const std::string& user_id) const;
	// token is an object.
	void store(const std::string& user_id, const portus::Json& token) const;

	// The address of the person's Google account, or nullopt unless Google has confirmed it.
	[[nodiscard]] std::optional<std::string> find_email(const std::string& user_id) const;
	// find_email, refused with 409 when there is none.
	[[nodiscard]] std::string email(const std::string& user_id) const;

	// An access token of an account that hosts spaces, good for at least a minute. Requests that need a new one at the
	// same time get the same one, and the end of one of them does not break off the refresh.
	[[nodiscard]] std::string access_token(const std::string& user_id);

private:
	[[nodiscard]] std::string current_or_new_token(const std::string& user_id) const;
	[[nodiscard]] std::string refresh(const std::string& user_id, portus::Json token) const;

	cernere::ProjectRequest ask_cernere_;
	http::HttpCall call_google_;
	std::string client_id_;
	std::string client_secret_;
	std::mutex mutex_;
	std::map<std::string, std::shared_future<std::string>, std::less<>> refreshes_;	// the ones under way
};

}
