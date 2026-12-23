#pragma once
// The route table (runtime.md §2.2). Only rows listed here are reachable; the first matching row wins, so the
// order follows the Node mount table. Later stages add their areas' rows between the manifest and the assets.
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "auth/token_verifier.hpp"
#include "cernere/composite_metadata.hpp"
#include "cernere/project_requests.hpp"
#include "checkin/attendance_notifier.hpp"
#include "facility/facility.hpp"
#include "http/admission.hpp"
#include "meet/meet_services.hpp"
#include "meetings/meeting_services.hpp"
#include "persistence/sql_session.hpp"
#include "portus/http.hpp"
#include "portus/log.hpp"
#include "runtime/service_settings.hpp"

namespace aedilis::runtime {

// Shared by the routes. No pointer may be null and no function empty.
struct RouteServices {
	std::shared_ptr<persistence::SqlSession> database;
	std::shared_ptr<const auth::TokenVerifier> tokens;
	std::shared_ptr<const facility::FacilitySource> facilities;
	std::string booking_context_secret;	// GLAB_AEDILIS_CONTEXT_SECRET, "" when unset
	checkin::NotifyAttendance notify_attendance;
	cernere::ProjectRequest ask_cernere;
	cernere::AuthorityCall ask_authority;	// about delegations
	std::shared_ptr<const meetings::MeetingServices> meetings;
	std::shared_ptr<const meet::MeetServices> meet;
	portus::Logger log;
};

// public_root is <cwd>/public. Throws std::invalid_argument when a public asset is missing.
[[nodiscard]] std::vector<portus::RouteDef> service_routes(const ServiceSettings& settings,
	const RouteServices& services, const std::filesystem::path& public_root);

// The checks of these routes that come before the body. The server needs them together with the routes.
[[nodiscard]] http::Admission service_admission(const RouteServices& services);

}
