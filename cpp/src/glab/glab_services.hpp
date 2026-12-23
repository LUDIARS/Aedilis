#pragma once
// What the operations that GLab delegates work with. The areas are the same ones that serve direct requests.
#include <memory>

#include "auth/auth_identity.hpp"
#include "cernere/composite_delegation.hpp"
#include "facility/facility_routes.hpp"
#include "meet/meet_services.hpp"
#include "meetings/meeting_services.hpp"
#include "portus/log.hpp"
#include "reservation/reservation_services.hpp"

namespace aedilis::glab {

// No pointer may be null.
struct GlabServices {
	cernere::CompositeDelegations delegations;
	auth::UserIds admin_ids;	// AEDILIS_ADMIN_IDS; GLab has no say in who is an administrator here
	facility::FacilityServices facilities;
	reservation::ReservationServices reservations;
	std::shared_ptr<const meetings::MeetingServices> meetings;
	std::shared_ptr<const meet::MeetServices> meet;
	portus::Logger log;
};

}
