// The common answers of the reservation router (reservation.md §2.0).
#include "reservation/reservation_guard.hpp"

#include <stdexcept>

#include "http/node_reply.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::reservation;

template<class Error>
portus::Reply answer_to(const Error& error) {
	portus::RequestContext ctx;
	return guard_reservations([&error](portus::RequestContext&) -> portus::Reply { throw error; })(ctx);
}

bool is_uncached(const portus::Reply& reply) {
	return !reply.headers.empty() && reply.headers.back() == portus::HeaderList::value_type("Cache-Control", "private, no-store");
}

}

AEDILIS_TEST(reservation_answers_are_never_cached) {
	portus::RequestContext ctx;
	const portus::Reply reply = guard_reservations(
		[](portus::RequestContext&) { return aedilis::http::error_reply(401, "unauthorized"); })(ctx);
	CHECK(reply.status == 401);
	CHECK(reply.body == R"({"error":"unauthorized"})");
	CHECK(is_uncached(reply));
}

AEDILIS_TEST(reservation_errors_get_the_answers_of_node) {
	const portus::Reply conflict = answer_to(ReservationConflict());
	CHECK(conflict.status == 409);
	CHECK(conflict.body == R"({"error":"reservation_conflict","code":"RESERVATION_CONFLICT"})");
	const portus::Reply empty = answer_to(EmptyBookingTime());
	CHECK(empty.status == 400);
	CHECK(empty.body == R"({"error":"bad_request","code":"startAt must precede endAt"})");
	const portus::Reply other = answer_to(std::runtime_error("private value"));
	CHECK(other.status == 503);
	CHECK(other.body == R"({"error":"booking_access_unavailable"})");
	for (const portus::Reply* const reply : {&conflict, &empty, &other}) CHECK(is_uncached(*reply));
}
