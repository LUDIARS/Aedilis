#pragma once
// The facilities and reservations for GLab (makeGlabReservationTarget; glab.md §2.4). The handlers are those of a
// direct login; they check again and again that the request may still go on.
#include "auth/authenticated_route.hpp"
#include "facility/facility_routes.hpp"
#include "glab/delegated_call.hpp"
#include "glab/glab_services.hpp"
#include "portus/http.hpp"
#include "reservation/reservation_services.hpp"

namespace aedilis::glab {

using MakeFacilityHandler = auth::AuthenticatedHandler (*)(facility::FacilityServices services);
using MakeReservationHandler = auth::AuthenticatedHandler (*)(reservation::ReservationServices services);

// Every failure is a 500, also when the delegation ends, as Node has no reply of its own there.
[[nodiscard]] portus::Reply run_facility_operation(const GlabServices& services, MakeFacilityHandler make_handler,
	const DelegatedCall& call);

// Every failure is the 503 of guard_reservations, also when the delegation ends.
[[nodiscard]] portus::Reply run_reservation_operation(const GlabServices& services,
	MakeReservationHandler make_handler, const DelegatedCall& call);

}
