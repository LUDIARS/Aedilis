#include "reservation/reservation_guard.hpp"

#include <exception>
#include <utility>

#include "http/node_reply.hpp"
#include "reservation/booking_request.hpp"

namespace aedilis::reservation {

namespace {

portus::Reply reply_of(const portus::Handler& handler, portus::RequestContext& ctx) {
	try {
		return handler(ctx);
	} catch (const ReservationConflict&) {
		return conflict_reply();
	} catch (const EmptyBookingTime&) {
		return empty_time_reply();
	} catch (const std::exception&) {
		return http::error_reply(503, "booking_access_unavailable");
	}
}

}

portus::Reply conflict_reply() {
	return http::error_reply(409, "reservation_conflict", "RESERVATION_CONFLICT");
}

portus::Handler guard_reservations(portus::Handler next) {
	return [next = std::move(next)](portus::RequestContext& ctx) -> portus::Reply {
		portus::Reply reply = reply_of(next, ctx);
		reply.headers.emplace_back("Cache-Control", "private, no-store");
		return reply;
	};
}

}
