#include "meetings/failure_name.hpp"

#include "booking_access/booking_context.hpp"
#include "cernere/composite_error.hpp"
#include "persistence/db_error.hpp"
#include "portus/net.hpp"

namespace aedilis::meetings {

std::string_view failure_name(const std::exception& error) noexcept {
	if (dynamic_cast<const persistence::DatabaseError*>(&error)) return "DatabaseError";
	if (dynamic_cast<const cernere::CompositeError*>(&error)) return "CompositeError";
	if (dynamic_cast<const portus::FetchError*>(&error)) return "FetchError";
	if (dynamic_cast<const booking_access::InvalidBookingContext*>(&error)) return "InvalidBookingContext";
	return "Error";
}

}
