#pragma once
// The closed set of reasons for which a GPS check-in is refused (CONTRACTS §6 G3, checkin.md §2.3).
#include <string_view>

#include "portus/http.hpp"

namespace aedilis::checkin {

enum class GpsRefusal {
	InvalidInput,
	StatementInvalid,
	UnknownGateway,
	FacilityMismatch,
	StatementStale,
	AccuracyTooLow,
	OutOfRange,
	PhotoInvalid,
	ExifMissing,
	ExifTimeOutOfWindow,
	ExifLocationOutOfRange,
	PhotoReused,
	RateLimited,
};

// "invalid_input", "statement_invalid", ….
[[nodiscard]] std::string_view to_text(GpsRefusal refusal) noexcept;

// {"error":<to_text>} with the status of the reason.
[[nodiscard]] portus::Reply gps_refusal_reply(GpsRefusal refusal);

}
