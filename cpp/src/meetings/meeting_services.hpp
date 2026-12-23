#pragma once
// What the meeting handlers work with.
#include <memory>
#include <string>

#include "auth/token_verifier.hpp"
#include "cernere/project_requests.hpp"
#include "facility/facility.hpp"
#include "http/http_call.hpp"
#include "meetings/meeting_config.hpp"
#include "meetings/meeting_sessions.hpp"
#include "meetings/request_rate.hpp"
#include "persistence/sql_session.hpp"
#include "portus/log.hpp"

namespace aedilis::meetings {

// No pointer may be null and no function empty.
struct MeetingServices {
	std::shared_ptr<persistence::SqlSession> database;
	std::shared_ptr<const auth::TokenVerifier> tokens;
	std::shared_ptr<const facility::FacilitySource> facilities;
	std::string booking_context_secret;	// GLAB_AEDILIS_CONTEXT_SECRET, "" refuses every assertion of GLab
	MeetingConfig config;
	std::shared_ptr<MeetingSessions> sessions;
	std::shared_ptr<RequestRate> rate;
	cernere::ProjectRequest ask_cernere;
	http::HttpCall ask_concordia;
	portus::Logger log;
};

}
