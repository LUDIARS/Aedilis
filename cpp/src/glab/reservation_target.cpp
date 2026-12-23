#include "glab/reservation_target.hpp"

#include <utility>

#include "http/request_check.hpp"
#include "reservation/reservation_guard.hpp"
#include "runtime/unhandled_error_guard.hpp"

namespace aedilis::glab {

namespace {

http::RequestCheck active_check(const DelegatedCall& call) {
	return [&call](const portus::RequestContext&) { call.assert_active(); };
}

}

portus::Reply run_facility_operation(const GlabServices& services, MakeFacilityHandler make_handler,
	const DelegatedCall& call) {
	facility::FacilityServices facilities = services.facilities;
	facilities.assert_active = active_check(call);
	const auth::AuthenticatedHandler handler = make_handler(std::move(facilities));
	portus::Reply reply = runtime::unhandled_error_guard(services.log)(call.ctx,
		[&handler, &call] { return handler(call.ctx, call.caller); });
	reply.headers.emplace_back("Cache-Control", "private, no-store");
	return reply;
}

portus::Reply run_reservation_operation(const GlabServices& services, MakeReservationHandler make_handler,
	const DelegatedCall& call) {
	reservation::ReservationServices reservations = services.reservations;
	reservations.assert_active = active_check(call);
	const auth::AuthenticatedHandler handler = make_handler(std::move(reservations));
	return reservation::guard_reservations(
		[&handler, &call](portus::RequestContext& ctx) { return handler(ctx, call.caller); })(call.ctx);
}

}
