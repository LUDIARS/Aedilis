#pragma once
// The one Google OAuth web client of Aedilis, injected by Excubitor: calendar import, sign-in with Google and
// managed Meet use the same one (googleOAuthClientConfig).
#include <string>

#include "runtime/environment.hpp"

namespace aedilis::meetings {

// Both values are trimmed, and "" when unset: the features that need them then report themselves as not configured.
struct GoogleOAuthClientConfig {
	std::string client_id;		// public; sent to browsers
	std::string client_secret;	// must never reach a log, a response or an exception message
};

// Reads AEDILIS_GOOGLE_CLIENT_ID and AEDILIS_GOOGLE_CLIENT_SECRET only. Another service's GOOGLE_CLIENT_ID is never
// used in their place.
[[nodiscard]] GoogleOAuthClientConfig google_oauth_client_config(const runtime::Environment& env);

}
