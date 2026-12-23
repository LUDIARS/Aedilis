#pragma once
// The reservation handlers over in-memory tables, with "room-a", which takes one booking at a time, and "hall",
// which allows overlaps. Local time is UTC+9.
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "auth/authenticated_route.hpp"
#include "booking_access/booking_context.hpp"
#include "facility/local_facility_source.hpp"
#include "portus/util.hpp"
#include "reservation/reservation_guard.hpp"
#include "reservation/reservation_services.hpp"
#include "support/booking_assertion.hpp"
#include "support/booking_tables.hpp"

namespace aedilis::testing {

inline constexpr std::int64_t kHourMs = 3'600'000;
inline constexpr std::int64_t kTenOClock = 1'830'333'600'000;	// 2028-01-01T10:00:00Z

struct BookingRequest {
	std::string method = "GET";
	std::string target = "/api/reservations";
	std::string body;
	std::string caller = "alice";
	bool is_admin = false;
	std::string id;			// the path parameter
	std::string assertion;	// x-glab-booking-context, none when empty
};

class ReservationFixture {
public:
	ReservationFixture() {
		facility::Facility room;
		room.id = "room-a";
		room.name = "Room A";
		facility::Facility hall;
		hall.id = "hall";
		hall.name = "Hall";
		hall.allows_overlap = true;
		services.database = tables;
		services.facilities = std::make_shared<const facility::LocalFacilitySource>(
			std::vector<facility::Facility>{room, hall});
		services.context_secret = std::string(kContextSecret);
		services.local_to_utc = [](std::int64_t wall_ms) { return wall_ms - 9 * kHourMs; };
	}

	// Through guard_reservations, for a caller who is logged in.
	static portus::Reply ask(const auth::AuthenticatedHandler& handler, const BookingRequest& request) {
		portus::RequestContext ctx;
		ctx.method = request.method;
		ctx.target = request.target;
		ctx.path = request.target.substr(0, request.target.find('?'));
		ctx.body = request.body;
		ctx.params = portus::Json::object({{"id", request.id}});
		if (!request.assertion.empty()) ctx.headers.add(booking_access::kBookingContextHeader, request.assertion);
		auth::AuthIdentity caller;
		caller.user_id = request.caller;
		caller.is_admin = request.is_admin;
		return reservation::guard_reservations(
			[&handler, &caller](portus::RequestContext& guarded) { return handler(guarded, caller); })(ctx);
	}

	// A valid assertion that the caller of the request is a member of team "project-a", named "制作A".
	[[nodiscard]] static std::string team_assertion(const BookingRequest& request) {
		portus::Json statement = booking_statement();
		statement.set("userId", request.caller);
		statement.set("method", request.method);
		statement.set("path", request.target);
		statement.set("bodyHash", portus::hex(portus::sha256(request.body)));
		statement.set("expiresAt", portus::now_ms() + 20'000);
		return sign_booking_statement(statement);
	}

	// A confirmed booking of room-a from hours after ten o'clock, for one hour.
	reservation::Reservation& add(std::string id, std::string owner, int hours = 0) {
		reservation::Reservation booking;
		booking.id = std::move(id);
		booking.facility_id = "room-a";
		booking.owner_user_id = std::move(owner);
		booking.time = {kTenOClock + hours * kHourMs, kTenOClock + (hours + 1) * kHourMs};
		booking.purpose = "Meeting";
		booking.state = std::string(reservation::kConfirmed);
		booking.created_at = 1;
		booking.updated_at = 1;
		tables->rows.reservations.push_back(std::move(booking));
		return tables->rows.reservations.back();
	}

	std::shared_ptr<BookingTables> tables = std::make_shared<BookingTables>();
	reservation::ReservationServices services;
};

}
