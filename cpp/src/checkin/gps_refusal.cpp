#include "checkin/gps_refusal.hpp"

#include <utility>

#include "http/node_reply.hpp"

namespace aedilis::checkin {

namespace {

struct Answer {
	int status;
	std::string_view error;
};

constexpr Answer answer_to(GpsRefusal refusal) noexcept {
	switch (refusal) {
	case GpsRefusal::InvalidInput: return {400, "invalid_input"};
	case GpsRefusal::StatementInvalid: return {400, "statement_invalid"};
	case GpsRefusal::UnknownGateway: return {400, "unknown_gateway"};
	case GpsRefusal::FacilityMismatch: return {403, "facility_mismatch"};
	case GpsRefusal::StatementStale: return {400, "statement_stale"};
	case GpsRefusal::AccuracyTooLow: return {400, "accuracy_too_low"};
	case GpsRefusal::OutOfRange: return {403, "out_of_range"};
	case GpsRefusal::PhotoInvalid: return {400, "photo_invalid"};
	case GpsRefusal::ExifMissing: return {400, "exif_missing"};
	case GpsRefusal::ExifTimeOutOfWindow: return {400, "exif_time_out_of_window"};
	case GpsRefusal::ExifLocationOutOfRange: return {403, "exif_location_out_of_range"};
	case GpsRefusal::PhotoReused: return {409, "photo_reused"};
	case GpsRefusal::RateLimited: return {429, "rate_limited"};
	}
	std::unreachable();
}

}

std::string_view to_text(GpsRefusal refusal) noexcept {
	return answer_to(refusal).error;
}

portus::Reply gps_refusal_reply(GpsRefusal refusal) {
	const Answer answer = answer_to(refusal);
	return http::error_reply(answer.status, answer.error);
}

}
