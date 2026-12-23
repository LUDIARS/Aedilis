// The answers of the GPS check-in (checkin.md §2.3).
#include "checkin/gps_refusal.hpp"

#include <string_view>
#include <utility>

#include "support/test.hpp"

using aedilis::checkin::gps_refusal_reply;
using aedilis::checkin::GpsRefusal;

AEDILIS_TEST(gps_refusals_have_their_status_and_word) {
	constexpr std::pair<GpsRefusal, std::pair<int, std::string_view>> kExpected[] = {
		{GpsRefusal::InvalidInput, {400, R"({"error":"invalid_input"})"}},
		{GpsRefusal::StatementInvalid, {400, R"({"error":"statement_invalid"})"}},
		{GpsRefusal::UnknownGateway, {400, R"({"error":"unknown_gateway"})"}},
		{GpsRefusal::FacilityMismatch, {403, R"({"error":"facility_mismatch"})"}},
		{GpsRefusal::StatementStale, {400, R"({"error":"statement_stale"})"}},
		{GpsRefusal::AccuracyTooLow, {400, R"({"error":"accuracy_too_low"})"}},
		{GpsRefusal::OutOfRange, {403, R"({"error":"out_of_range"})"}},
		{GpsRefusal::PhotoInvalid, {400, R"({"error":"photo_invalid"})"}},
		{GpsRefusal::ExifMissing, {400, R"({"error":"exif_missing"})"}},
		{GpsRefusal::ExifTimeOutOfWindow, {400, R"({"error":"exif_time_out_of_window"})"}},
		{GpsRefusal::ExifLocationOutOfRange, {403, R"({"error":"exif_location_out_of_range"})"}},
		{GpsRefusal::PhotoReused, {409, R"({"error":"photo_reused"})"}},
		{GpsRefusal::RateLimited, {429, R"({"error":"rate_limited"})"}},
	};
	for (const auto& [refusal, answer] : kExpected) {
		const portus::Reply reply = gps_refusal_reply(refusal);
		CHECK(reply.status == answer.first);
		CHECK(reply.body == answer.second);
	}
}
