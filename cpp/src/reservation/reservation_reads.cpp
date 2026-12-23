#include "reservation/reservation_reads.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "booking_access/audience_store.hpp"
#include "booking_access/request_principal.hpp"
#include "http/node_reply.hpp"
#include "reservation/minute_time.hpp"
#include "reservation/reservation_store.hpp"
#include "reservation/reservation_view.hpp"

namespace aedilis::reservation {

namespace {

using booking_access::BookingAudience;
using booking_access::BookingPrincipal;
using booking_access::BookingResource;
using persistence::SqlSession;

portus::Reply items_reply(portus::Json items) {
	return http::json_reply(portus::Json::object({{"items", std::move(items)}}));
}

std::optional<std::int64_t> time_parameter(const portus::RequestContext& ctx, std::string_view name,
	const portus::LocalTimeToUtc& local_to_utc) {
	std::optional<std::string> text = ctx.query_first(name);
	if (!text) return std::nullopt;
	return parse_minute(portus::Json(std::move(*text)), local_to_utc);
}

ReservationFilter requested_filter(const portus::RequestContext& ctx, const portus::LocalTimeToUtc& local_to_utc) {
	ReservationFilter filter;
	filter.facility_id = ctx.query_first("facility");
	if (filter.facility_id && filter.facility_id->empty()) filter.facility_id.reset();
	filter.from = time_parameter(ctx, "from", local_to_utc);
	filter.to = time_parameter(ctx, "to", local_to_utc);
	return filter;
}

portus::Json visible_items(SqlSession& session, const ReservationFilter& filter, const BookingPrincipal& principal) {
	portus::Json items = portus::Json::array();
	for (const Reservation& reservation : list_reservations(session, filter)) {
		BookingAudience audience =
			booking_access::read_audience(session, BookingResource::Reservation, reservation.id);
		const bool is_owner = reservation.owner_user_id == principal.user_id;
		if (!booking_access::can_read_booking(audience, principal, is_owner)) continue;
		items.push_back(reservation_json(reservation, read_details(session, reservation, std::move(audience))));
	}
	return items;
}

portus::Json public_items(SqlSession& session) {
	portus::Json items = portus::Json::array();
	for (const Reservation& reservation : list_reservations(session)) {
		std::optional<BookingAudience> audience =
			booking_access::find_audience(session, BookingResource::Reservation, reservation.id);
		if (!audience || audience->visibility != booking_access::Visibility::Public) continue;
		items.push_back(public_reservation_json(reservation, read_details(session, reservation, std::move(*audience))));
	}
	return items;
}

}

portus::Reply reservation_capabilities(portus::RequestContext&, const auth::AuthIdentity&) {
	return http::json_reply(portus::Json::object({{"groupContextVersion", 1}}));
}

portus::Handler list_public_reservations(ReservationServices services) {
	return [services = std::move(services)](portus::RequestContext&) -> portus::Reply {
		return items_reply(services.database->transact(&public_items));
	};
}

auth::AuthenticatedHandler list_visible_reservations(ReservationServices services) {
	return [services = std::move(services)](portus::RequestContext& ctx,
		const auth::AuthIdentity& caller) -> portus::Reply {
		const ReservationFilter filter = requested_filter(ctx, services.local_to_utc);
		const BookingPrincipal principal = booking_access::booking_principal(ctx, caller, services.context_secret);
		portus::Json items = services.database->transact(
			[&](SqlSession& session) { return visible_items(session, filter, principal); });
		services.assert_active(ctx);
		return items_reply(std::move(items));
	};
}

auth::AuthenticatedHandler list_own_reservations(ReservationServices services) {
	return [services = std::move(services)](portus::RequestContext& ctx,
		const auth::AuthIdentity& caller) -> portus::Reply {
		portus::Json items = portus::Json::array();
		for (const Reservation& reservation : list_reservations_of(*services.database, caller.user_id)) {
			items.push_back(reservation_view(*services.database, reservation));
		}
		services.assert_active(ctx);
		return items_reply(std::move(items));
	};
}

}
