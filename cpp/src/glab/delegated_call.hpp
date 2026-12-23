#pragma once
// A request from GLab whose delegation Cernere has confirmed. It ends with the delegation, after at most 30 seconds,
// and with its connection.
#include <cstdint>
#include <stdexcept>
#include <string_view>

#include "auth/auth_identity.hpp"
#include "booking_access/booking_group.hpp"
#include "portus/http.hpp"

namespace aedilis::glab {

// The request may do nothing more: 408.
class DelegationEnded : public std::runtime_error {
public:
	DelegationEnded() : std::runtime_error("The delegated request has ended") {}
};

struct DelegatedCall {
	portus::RequestContext& ctx;
	auth::AuthIdentity caller;		// as Cernere names them; nothing in the request does
	std::int64_t expires_at = 0;	// milliseconds since 1970

	// Throws DelegationEnded. Call it right before anything changes and before the answer.
	void assert_active() const;
};

// The caller with the groups GLab has signed for exactly this request. The statement expires, so ask again before
// relying on it later. context_secret is GLAB_AEDILIS_CONTEXT_SECRET. Throws booking_access::InvalidBookingContext,
// also for a body that is not UTF-8, because its signed hash could belong to another body.
[[nodiscard]] booking_access::BookingPrincipal signed_principal(const DelegatedCall& call,
	std::string_view context_secret);

}
