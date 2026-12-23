#pragma once
// What the reservation handlers work with.
#include <memory>
#include <string>

#include "facility/facility.hpp"
#include "http/request_check.hpp"
#include "persistence/sql_session.hpp"
#include "portus/text.hpp"

namespace aedilis::reservation {

// No pointer may be null.
struct ReservationServices {
	std::shared_ptr<persistence::SqlSession> database;
	std::shared_ptr<const facility::FacilitySource> facilities;
	std::string context_secret;				// GLAB_AEDILIS_CONTEXT_SECRET; "" refuses every assertion of GLab
	portus::LocalTimeToUtc local_to_utc;	// for times without an offset
	http::RequestCheck assert_active = &http::always_active;
};

}
