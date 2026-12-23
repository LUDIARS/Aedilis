// The checks of booking bodies that need nothing but the body (reservation.md §2.2).
#include "reservation/booking_request.hpp"

#include <string_view>

#include "support/test.hpp"

namespace {

using namespace aedilis::reservation;
using portus::Json;

constexpr std::int64_t kTen = 1'830'333'600'000;	// 2028-01-01T10:00:00Z
constexpr std::int64_t kHour = 3'600'000;

// "<status> <body>" of the refusal, or "" when the body is accepted.
template<class Value>
std::string refusal(const std::expected<Value, portus::Reply>& result) {
	return result ? std::string() : std::to_string(result.error().status) + " " + result.error().body;
}

std::string refused_booking(std::string_view body) {
	return refusal(read_new_booking(Json::parse(body), {}));
}

std::string refused_change(std::string_view body) {
	return refusal(read_time_change(Json::parse(body), {}));
}

constexpr std::string_view kNoFacility = R"(400 {"error":"bad_request","code":"facilityId required"})";
constexpr std::string_view kInvalidTime = R"(400 {"error":"bad_request","code":"startAt/endAt invalid"})";
constexpr std::string_view kEmptyTime = R"(400 {"error":"bad_request","code":"startAt must precede endAt"})";

}

AEDILIS_TEST(new_booking_is_read) {
	const auto booking = read_new_booking(Json::parse(
		R"({"facilityId":"room-a","startAt":"2028-01-01T10:00:30Z","endAt":"2028-01-01T11:00:00Z","purpose":"定例"})"), {});
	CHECK(booking && booking->facility_id == "room-a");
	CHECK(booking && booking->time == (TimeSpan{kTen, kTen + kHour}));
	CHECK(booking && booking->purpose == "定例");
}

AEDILIS_TEST(new_booking_with_another_purpose_type_has_none) {
	const auto booking = read_new_booking(Json::parse(
		R"({"facilityId":"a","startAt":"2028-01-01T10:00:00Z","endAt":"2028-01-01T11:00:00Z","purpose":5})"), {});
	CHECK(booking && booking->purpose.empty());
}

AEDILIS_TEST(new_booking_reports_the_first_problem) {
	for (const char* const body : {"{}", "5", "[]", R"({"facilityId":""})", R"({"facilityId":0})",
			R"({"facilityId":null,"startAt":"x"})"}) {
		CHECK(refused_booking(body) == kNoFacility);
	}
	CHECK(refused_booking(R"({"facilityId":5})") == kInvalidTime);
	CHECK(refused_booking(R"({"facilityId":"a","startAt":1830333600000,"endAt":1830337200000})") == kInvalidTime);
	CHECK(refused_booking(R"({"facilityId":"a","startAt":"2028-01-01T10:00:00Z"})") == kInvalidTime);
	// Equal after the seconds are cut off.
	CHECK(refused_booking(R"({"facilityId":5,"startAt":"2028-01-01T10:00:00Z","endAt":"2028-01-01T10:00:59Z"})")
		== kEmptyTime);
	CHECK(refused_booking(R"({"facilityId":5,"startAt":"2028-01-01T10:00:00Z","endAt":"2028-01-01T11:00:00Z"})")
		== R"(404 {"error":"facility_not_found"})");
}

AEDILIS_TEST(time_change_moves_only_the_given_ends) {
	const TimeSpan current{kTen, kTen + kHour};
	CHECK(read_time_change(Json::parse("{}"), {})->applied_to(current) == current);
	CHECK(read_time_change(Json::parse(R"({"endAt":"2028-01-01T12:00:00Z"})"), {})->applied_to(current)
		== (TimeSpan{kTen, kTen + 2 * kHour}));
	CHECK(read_time_change(Json::parse(R"({"startAt":"2028-01-01T12:00:00Z"})"), {})->applied_to(current).is_empty());
}

AEDILIS_TEST(time_change_refuses_null_and_other_types) {
	CHECK(refused_change(R"({"startAt":null})") == kInvalidTime);
	CHECK(refused_change(R"({"endAt":1830333600000})") == kInvalidTime);
	CHECK(refused_change(R"({"startAt":"2028-01-01T10:00:00Z","endAt":"soon"})") == kInvalidTime);
}
