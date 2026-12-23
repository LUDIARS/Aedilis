#include "reservation/reservation_writes.hpp"

#include <exception>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "booking_access/audience_store.hpp"
#include "booking_access/request_principal.hpp"
#include "facility/facility_cache.hpp"
#include "http/node_reply.hpp"
#include "http/request_body.hpp"
#include "portus/util.hpp"
#include "reservation/booking_request.hpp"
#include "reservation/purpose_text.hpp"
#include "reservation/reservation_guard.hpp"
#include "reservation/reservation_store.hpp"
#include "reservation/reservation_view.hpp"

namespace aedilis::reservation {

namespace {

using booking_access::BookingAudience;
using booking_access::BookingPrincipal;
using booking_access::BookingResource;
using persistence::SqlSession;

portus::Reply not_found() {
	return http::error_reply(404, "not_found");
}

portus::Reply managed_by_meeting() {
	return http::error_reply(409, "manage_reservation_from_meeting");
}

portus::Reply refused_audience() {
	return http::error_reply(403, "invalid_booking_audience");
}

portus::Reply reservation_reply(portus::Json view, int status = 200) {
	return http::json_reply(portus::Json::object({{"reservation", std::move(view)}}), status);
}

// Verifies GLab's assertion again at every call, because it expires.
BookingPrincipal current_principal(const ReservationServices& services, const portus::RequestContext& ctx,
	const auth::AuthIdentity& caller) {
	return booking_access::booking_principal(ctx, caller, services.context_secret);
}

// Whether the facility accepts overlapping bookings, after refreshing its cache entry. nullopt when the master does
// not have it.
std::optional<bool> refreshed_overlap_rule(const ReservationServices& services, const portus::RequestContext& ctx,
	std::string_view facility_id) {
	const std::optional<facility::Facility> facility = services.facilities->find(facility_id);
	if (!facility) return std::nullopt;
	services.assert_active(ctx);
	return facility::sync_facility_cache(*services.database, services.facilities->source_name(), *facility,
		portus::now_ms());
}

// The check that counts. Call it in the transaction that writes the booking.
void refuse_conflict(SqlSession& session, std::string_view facility_id, const TimeSpan& time,
	std::string_view ignored_id = {}) {
	const std::optional<facility::CachedFacility> facility = facility::find_cached_facility(session, facility_id);
	const bool allows_overlap = facility && facility->allows_overlap;
	if (!allows_overlap && has_conflict(session, facility_id, time, ignored_id)) throw ReservationConflict();
}

Reservation store_booking(SqlSession& session, const ReservationServices& services, const portus::RequestContext& ctx,
	const auth::AuthIdentity& caller, const portus::Json& body, const NewBooking& booking) {
	refuse_conflict(session, booking.facility_id, booking.time);
	const BookingAudience audience =
		booking_access::parse_audience(body, current_principal(services, ctx, caller));
	services.assert_active(ctx);
	Reservation created = insert_reservation(session, booking.facility_id, caller.user_id, booking.time,
		booking.purpose, portus::now_ms());
	booking_access::save_audience(session, BookingResource::Reservation, created.id, audience);
	return created;
}

portus::Reply book(const ReservationServices& services, const portus::RequestContext& ctx,
	const auth::AuthIdentity& caller) {
	const std::optional<portus::Json> body = http::truthy_json_body(ctx);
	if (!body) return http::error_reply(400, "bad_json");
	const BookingPrincipal principal = current_principal(services, ctx, caller);
	try {
		static_cast<void>(booking_access::parse_audience(*body, principal));
	} catch (const booking_access::InvalidAudience&) {
		return refused_audience();
	}
	std::expected<NewBooking, portus::Reply> booking = read_new_booking(*body, services.local_to_utc);
	if (!booking) return std::move(booking.error());
	const std::optional<bool> allows_overlap = refreshed_overlap_rule(services, ctx, booking->facility_id);
	if (!allows_overlap) return http::error_reply(404, "facility_not_found");
	if (!*allows_overlap && has_conflict(*services.database, booking->facility_id, booking->time)) {
		return conflict_reply();
	}
	const Reservation created = services.database->transact([&](SqlSession& session) {
		return store_booking(session, services, ctx, caller, *body, *booking);
	});
	return reservation_reply(reservation_view(*services.database, created), 201);
}

// The changed reservation, or nullopt when it is no longer the caller's to change.
std::optional<Reservation> store_change(SqlSession& session, const ReservationServices& services,
	const portus::RequestContext& ctx, const auth::AuthIdentity& caller, const std::string& id,
	const portus::Json& body, const TimeChange& time) {
	std::optional<Reservation> latest = find_reservation(session, id);
	if (!latest || latest->is_cancelled() || latest->owner_user_id != caller.user_id) return std::nullopt;
	latest->time = time.applied_to(latest->time);
	if (latest->time.is_empty()) throw EmptyBookingTime();
	// Also when only the purpose changes, as in Node.
	refuse_conflict(session, latest->facility_id, latest->time, id);
	const BookingPrincipal principal = current_principal(services, ctx, caller);
	const BookingAudience audience = booking_access::parse_audience(body, principal,
		booking_access::read_audience(session, BookingResource::Reservation, id));
	services.assert_active(ctx);
	if (std::optional<std::string> purpose = changed_purpose(body.at("purpose"))) latest->purpose = std::move(*purpose);
	latest->updated_at = portus::now_ms();
	save_reservation(session, *latest);
	booking_access::save_audience(session, BookingResource::Reservation, id, audience);
	return latest;
}

portus::Reply change(const ReservationServices& services, const portus::RequestContext& ctx,
	const auth::AuthIdentity& caller) {
	SqlSession& database = *services.database;
	const std::string& id = ctx.params.at("id").as_string();
	if (meeting_of_reservation(database, id)) return managed_by_meeting();
	const std::optional<Reservation> current = find_reservation(database, id);
	if (!current || current->is_cancelled()) return not_found();
	if (current->owner_user_id != caller.user_id) return http::error_reply(403, "forbidden", "owner only");
	const std::optional<portus::Json> body = http::truthy_json_body(ctx);
	if (!body) return http::error_reply(400, "bad_json");
	const BookingPrincipal principal = current_principal(services, ctx, caller);
	try {
		static_cast<void>(booking_access::parse_audience(*body, principal,
			booking_access::read_audience(database, BookingResource::Reservation, id)));
	} catch (const std::exception&) {
		// As in Node, a failure to read the current audience is the same refusal.
		return refused_audience();
	}
	std::expected<TimeChange, portus::Reply> requested = read_time_change(*body, services.local_to_utc);
	if (!requested) return std::move(requested.error());
	const TimeSpan time = requested->applied_to(current->time);
	if (time.is_empty()) return empty_time_reply();
	if (time != current->time) {
		const bool allows_overlap = refreshed_overlap_rule(services, ctx, current->facility_id).value_or(false);
		if (!allows_overlap && has_conflict(database, current->facility_id, time, id)) return conflict_reply();
	}
	const std::optional<Reservation> updated = database.transact([&](SqlSession& session) {
		return store_change(session, services, ctx, caller, id, *body, *requested);
	});
	if (!updated) return not_found();
	return reservation_reply(reservation_view(database, *updated));
}

portus::Reply cancel(SqlSession& session, const ReservationServices& services, const portus::RequestContext& ctx,
	const auth::AuthIdentity& caller) {
	const std::string& id = ctx.params.at("id").as_string();
	if (meeting_of_reservation(session, id)) return managed_by_meeting();
	std::optional<Reservation> reservation = find_reservation(session, id);
	if (!reservation || reservation->is_cancelled()) return not_found();
	const bool is_owner = reservation->owner_user_id == caller.user_id;
	if (!is_owner && !caller.is_admin) return http::error_reply(403, "forbidden", "owner or admin only");
	services.assert_active(ctx);
	reservation->state = kCancelled;
	reservation->updated_at = portus::now_ms();
	save_reservation(session, *reservation);
	if (is_owner) return reservation_reply(reservation_view(session, *reservation));
	return reservation_reply(portus::Json::object({{"id", reservation->id}, {"state", reservation->state}}));
}

}

auth::AuthenticatedHandler post_reservation(ReservationServices services) {
	return [services = std::move(services)](portus::RequestContext& ctx, const auth::AuthIdentity& caller) {
		return book(services, ctx, caller);
	};
}

auth::AuthenticatedHandler patch_reservation(ReservationServices services) {
	return [services = std::move(services)](portus::RequestContext& ctx, const auth::AuthIdentity& caller) {
		return change(services, ctx, caller);
	};
}

auth::AuthenticatedHandler delete_reservation(ReservationServices services) {
	return [services = std::move(services)](portus::RequestContext& ctx, const auth::AuthIdentity& caller) {
		return services.database->transact(
			[&](SqlSession& session) { return cancel(session, services, ctx, caller); });
	};
}

}
