#pragma once
// Google as managed Meet sees it: it accepts every code and token, makes spaces and remembers who was added to them.
// Thread-safety: not thread-safe.
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "http/http_call.hpp"
#include "portus/json.hpp"

namespace aedilis::testing {

struct GoogleCall {
	std::string name;	// "POST https://meet.googleapis.com/v2/spaces"
	portus::FetchRequest request;
};

class FakeGoogle {
public:
	[[nodiscard]] http::HttpCall function();

	std::vector<GoogleCall> calls;
	// Runs before a call is answered. What it throws is what becomes of the call.
	std::function<void(const GoogleCall&)> before_answer;

	// The answers to a code or a refresh, and about whose account it is.
	portus::Json token_answer = portus::Json::object({
		{"access_token", "private-access"},
		{"refresh_token", "private-refresh"},
		{"expires_in", 3600},
		{"scope", "openid email https://www.googleapis.com/auth/meetings.space.created "
			"https://www.googleapis.com/auth/meetings.space.settings"},
	});
	portus::Json account = portus::Json::object({
		{"sub", "google-sub"},
		{"email", "owner@example.com"},
		{"email_verified", true},
		{"hd", "example.com"},
	});
	// The members of every space, as {name, email, role}.
	std::vector<portus::Json> members;

	// How many calls have this name.
	[[nodiscard]] int count(std::string_view name) const;
	// How many spaces were asked for.
	[[nodiscard]] int space_count() const { return count("POST https://meet.googleapis.com/v2/spaces"); }
	// The calls so far by the part of the name after the last "/", in order and joined with spaces.
	[[nodiscard]] std::string steps() const;

private:
	[[nodiscard]] portus::Json answer(const GoogleCall& call);

	int made_spaces_ = 0;
};

// An answer with this status and body.
[[nodiscard]] portus::FetchResponse fetch_answer(int status, std::string body);

}
