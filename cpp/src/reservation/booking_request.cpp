#include "reservation/booking_request.hpp"

#include "http/node_reply.hpp"
#include "http/request_body.hpp"
#include "reservation/minute_time.hpp"

namespace aedilis::reservation {

namespace {

constexpr const char* kBadRequest = "bad_request";

std::unexpected<portus::Reply> unreadable_time() {
	return std::unexpected(http::error_reply(400, kBadRequest, "startAt/endAt invalid"));
}

}

std::expected<NewBooking, portus::Reply> read_new_booking(const portus::Json& body,
	const portus::LocalTimeToUtc& local_to_utc) {
	const portus::Json& facility_id = body.at("facilityId");
	if (!http::is_truthy(facility_id)) {
		return std::unexpected(http::error_reply(400, kBadRequest, "facilityId required"));
	}
	const std::optional<std::int64_t> start_at = parse_minute(body.at("startAt"), local_to_utc);
	const std::optional<std::int64_t> end_at = parse_minute(body.at("endAt"), local_to_utc);
	if (!start_at || !end_at) return unreadable_time();
	const TimeSpan time{*start_at, *end_at};
	if (time.is_empty()) return std::unexpected(empty_time_reply());
	if (!facility_id.is_string()) return std::unexpected(http::error_reply(404, "facility_not_found"));
	return NewBooking{facility_id.as_string(), time, body.at("purpose").as_string()};
}

std::expected<TimeChange, portus::Reply> read_time_change(const portus::Json& body,
	const portus::LocalTimeToUtc& local_to_utc) {
	TimeChange change;
	if (const portus::Json* const start_at = body.find("startAt")) {
		change.start_at = parse_minute(*start_at, local_to_utc);
		if (!change.start_at) return unreadable_time();
	}
	if (const portus::Json* const end_at = body.find("endAt")) {
		change.end_at = parse_minute(*end_at, local_to_utc);
		if (!change.end_at) return unreadable_time();
	}
	return change;
}

portus::Reply empty_time_reply() {
	return http::error_reply(400, kBadRequest, "startAt must precede endAt");
}

}
