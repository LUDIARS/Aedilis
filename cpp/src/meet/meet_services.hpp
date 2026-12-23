#pragma once
// What the handlers of managed Meet work with. /api/meet and the GLab delegation share one set.
#include <memory>
#include <string>

#include "auth/token_verifier.hpp"
#include "cernere/project_requests.hpp"
#include "http/http_call.hpp"
#include "meet/google_tokens.hpp"
#include "meet/meet_config.hpp"
#include "meet/meet_oauth.hpp"
#include "meet/space_provisioner.hpp"
#include "persistence/sql_session.hpp"
#include "portus/log.hpp"

namespace aedilis::meet {

// What the service gives to managed Meet. No pointer may be null and no function empty.
struct MeetSetup {
	std::shared_ptr<persistence::SqlSession> database;
	std::shared_ptr<const auth::TokenVerifier> tokens;
	std::string booking_context_secret;	// GLAB_AEDILIS_CONTEXT_SECRET, "" refuses every assertion of GLab
	MeetConfig config;
	cernere::ProjectRequest ask_cernere;
	http::HttpCall call_google;
	portus::Logger log;
};

struct MeetServices {
	std::shared_ptr<persistence::SqlSession> database;
	std::shared_ptr<const auth::TokenVerifier> tokens;
	std::string booking_context_secret;
	MeetConfig config;
	std::shared_ptr<GoogleTokens> google_tokens;
	std::shared_ptr<const MeetOAuth> oauth;
	std::shared_ptr<SpaceProvisioner> spaces;
	portus::Logger log;
};

[[nodiscard]] std::shared_ptr<const MeetServices> make_meet_services(MeetSetup setup);

}
