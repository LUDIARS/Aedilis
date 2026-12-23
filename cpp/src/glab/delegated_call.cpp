#include "glab/delegated_call.hpp"

#include "booking_access/booking_context.hpp"
#include "booking_access/request_principal.hpp"
#include "portus/util.hpp"

namespace aedilis::glab {

void DelegatedCall::assert_active() const {
	if (ctx.client_disconnected() || expires_at <= portus::now_ms()) throw DelegationEnded();
}

booking_access::BookingPrincipal signed_principal(const DelegatedCall& call, std::string_view context_secret) {
	if (!portus::utf8_valid(call.ctx.body)) throw booking_access::InvalidBookingContext();
	return booking_access::booking_principal(call.ctx, call.caller, context_secret);
}

}
