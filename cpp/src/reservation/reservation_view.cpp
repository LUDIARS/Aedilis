#include "reservation/reservation_view.hpp"

#include <utility>

#include "booking_access/audience_store.hpp"
#include "facility/facility_cache.hpp"
#include "persistence/user_display_cache.hpp"
#include "reservation/reservation_store.hpp"

namespace aedilis::reservation {

namespace {

enum class Owner {
	Shown,
	Hidden,
};

portus::Json text_or_null(const std::optional<std::string>& text) {
	return text ? portus::Json(*text) : portus::Json();
}

portus::Json view_json(const Reservation& reservation, const ReservationDetails& details, Owner owner) {
	portus::Json json = portus::Json::object({{"id", reservation.id}, {"facility_id", reservation.facility_id}});
	if (owner == Owner::Shown) json.set("owner_user_id", reservation.owner_user_id);
	json.set("start_at", reservation.time.start_at);
	json.set("end_at", reservation.time.end_at);
	json.set("purpose", reservation.purpose);
	json.set("state", reservation.state);
	json.set("created_at", reservation.created_at);
	json.set("updated_at", reservation.updated_at);
	booking_access::add_audience(json, details.audience);
	json.set("meeting_id", text_or_null(details.meeting_id));
	json.set("facility_name", text_or_null(details.facility_name));
	if (owner == Owner::Shown) json.set("owner_display_name", text_or_null(details.owner_display_name));
	return json;
}

}

ReservationDetails read_details(persistence::SqlSession& session, const Reservation& reservation,
	booking_access::BookingAudience audience) {
	ReservationDetails details;
	details.audience = std::move(audience);
	details.meeting_id = meeting_of_reservation(session, reservation.id);
	if (auto facility = facility::find_cached_facility(session, reservation.facility_id)) {
		details.facility_name = std::move(facility->display_name);
	}
	details.owner_display_name = persistence::find_user_display(session, reservation.owner_user_id);
	return details;
}

portus::Json reservation_json(const Reservation& reservation, const ReservationDetails& details) {
	return view_json(reservation, details, Owner::Shown);
}

portus::Json public_reservation_json(const Reservation& reservation, const ReservationDetails& details) {
	return view_json(reservation, details, Owner::Hidden);
}

portus::Json reservation_view(persistence::SqlSession& session, const Reservation& reservation) {
	return reservation_json(reservation, read_details(session, reservation, booking_access::read_audience(session,
		booking_access::BookingResource::Reservation, reservation.id)));
}

}
