#include "meet/meet_config.hpp"

#include <optional>

#include "meet/redirect_uris.hpp"
#include "meetings/google_oauth_config.hpp"
#include "runtime/environment_names.hpp"

namespace aedilis::meet {

MeetConfig read_meet_config(const runtime::Environment& env, std::string_view public_origin) {
	const meetings::GoogleOAuthClientConfig google = meetings::google_oauth_client_config(env);
	// The earlier name counts only while the new one is unset: an empty list allows nothing.
	std::optional<std::string_view> redirect_uris = env.get(runtime::kEnvMeetGlabRedirectUris);
	if (!redirect_uris) redirect_uris = env.get(runtime::kEnvMeetExternalRedirectUris);
	return {
		.client_id = google.client_id,
		.client_secret = google.client_secret,
		.public_origin = std::string(public_origin),
		.glab_redirect_uris = parse_redirect_uris(redirect_uris.value_or(std::string_view())),
	};
}

}
