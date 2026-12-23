#pragma once
// The settings of managed Meet (meetConfig; meet.md §6).
#include <string>
#include <string_view>
#include <vector>

#include "runtime/environment.hpp"

namespace aedilis::meet {

struct MeetConfig {
	// The OAuth client of Aedilis. Both are "" while nobody has configured Google; the routes then say so.
	std::string client_id;
	std::string client_secret;	// must never reach a log, a response or an exception message
	std::string public_origin;	// of AEDILIS_PUBLIC_URL
	std::vector<std::string> glab_redirect_uris;	// as parse_redirect_uris returns them

	[[nodiscard]] bool is_configured() const noexcept { return !client_id.empty() && !client_secret.empty(); }
	[[nodiscard]] bool is_https() const noexcept { return public_origin.starts_with("https:"); }
	// Where Google sends people who started on our own page.
	[[nodiscard]] std::string callback_uri() const { return public_origin + "/api/meet/oauth/callback"; }
};

// public_origin is taken as it is.
[[nodiscard]] MeetConfig read_meet_config(const runtime::Environment& env, std::string_view public_origin);

}
