// Recording an attendance from a place and a photo (test/gps-checkin.test.ts, checkin.md §9.4), with the contract C-3.
#include "checkin/gps_checkin.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <expected>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "portus/crypto.hpp"
#include "support/checkin_fixture.hpp"
#include "support/photo_builder.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::checkin;
using namespace aedilis::testing;
using portus::Json;
using Result = std::expected<CheckedIn, GpsRefusal>;

constexpr std::int64_t kNow = 1'791'162'000'000;	// 2026-10-05T01:00:00Z
constexpr GeoPoint kPlace{35.681236, 139.767125};

Json statement_claims() {
	return Json::object({{"lanId", "lan-1"}, {"facilityId", "room-101"}, {"lat", kPlace.lat}, {"lon", kPlace.lon},
		{"radiusM", 50}, {"issuedAt", kNow}, {"purpose", "location"}});
}

Json statement_with(std::string name, Json value) {
	Json claims = statement_claims();
	claims.set(std::move(name), std::move(value));
	return claims;
}

GeoPoint north_of_place(double metres) {
	return {latitude_north_of(kPlace.lat, metres), kPlace.lon};
}

std::string photo_taken_at(std::int64_t time_ms, std::optional<GeoPoint> place = std::nullopt) {
	return build_jpeg(ExifSpec{exif_date_time(time_ms), "", place});
}

// One attempt. The photo is kept here because the input only borrows it.
struct Attempt {
	std::string photo = photo_taken_at(kNow);
	std::string user_id = "user-alice";
	GpsInput input{.location_statement = {}, .place = kPlace, .accuracy_m = 10, .measured_at = static_cast<double>(kNow),
		.photo_type = exif::PhotoType::Jpeg, .photo = {}};
};

// C-3: an accepted check-in is recorded as "gps"/"low", with a photo row that has neither the photo nor its place.
bool is_gps_record(const CheckinTables::Rows& rows, const Result& result) {
	if (!result) return !to_text(result.error()).empty();
	const auto attendance = std::ranges::find(rows.attendance, result->attendance_id, &StoredAttendance::id);
	const auto photo = std::ranges::find_if(rows.photos, [&](const StoredColumns& row) {
		return row.at("attendance_id") == result->attendance_id;
	});
	if (attendance == rows.attendance.end() || photo == rows.photos.end()) return false;
	std::set<std::string> columns;
	for (const auto& [name, value] : *photo) columns.insert(name);
	const std::string& hash = photo->at("photo_sha256");
	return attendance->record.method == CheckinMethod::Gps && attendance->record.assurance == Assurance::Low
		&& columns == std::set<std::string>{"attendance_id", "created_at", "distance_m", "exif_taken_at", "photo_sha256",
			"result", "user_id"}
		&& hash.size() == 64 && hash.find_first_not_of("0123456789abcdef") == std::string::npos;
}

Result check_in(const CheckinFixture& fixture, Attempt attempt) {
	if (attempt.input.location_statement.empty()) {
		attempt.input.location_statement = fixture.gateway.sign(statement_claims());
	}
	attempt.input.photo = attempt.photo;
	Result result = process_gps_checkin(fixture.services, attempt.input, attempt.user_id, kNow);
	CHECK(is_gps_record(fixture.tables->rows, result));
	return result;
}

Result check_in_with_statement(const CheckinFixture& fixture, std::string statement) {
	Attempt attempt;
	attempt.input.location_statement = std::move(statement);
	return check_in(fixture, std::move(attempt));
}

Result check_in_with_photo(const CheckinFixture& fixture, std::string photo, std::string user_id = "user-alice") {
	Attempt attempt;
	attempt.photo = std::move(photo);
	attempt.user_id = std::move(user_id);
	return check_in(fixture, std::move(attempt));
}

// Nothing may be left of a refused attempt on empty tables.
bool is_refused(const Result& result, GpsRefusal refusal) {
	return !result && result.error() == refusal;
}

}

AEDILIS_TEST(gps_checkin_is_recorded) {
	const CheckinFixture fixture;
	const Result result = check_in(fixture, {});
	CHECK(result.has_value());
	CHECK(fixture.tables->rows.attendance.size() == 1);
	if (!result || fixture.tables->rows.attendance.empty()) return;
	const StoredAttendance& stored = fixture.tables->rows.attendance.front();
	CHECK(stored.record.facility_id == "room-101");
	CHECK(stored.record.lan_id == "lan-1");
	CHECK(stored.record.checked_in_at == kNow);
	CHECK(!result->reservation_id);
	CHECK(fixture.events.size() == 1);
	CHECK(fixture.events.front() == (AttendanceEvent{"user-alice", "room-101", kNow, std::nullopt}));
}

AEDILIS_TEST(gps_checkin_stores_only_hash_time_result_and_distance) {
	const CheckinFixture fixture;
	Attempt attempt;
	attempt.photo = photo_taken_at(kNow, kPlace);
	attempt.input.place = north_of_place(20);
	const std::string hash = portus::hex(portus::sha256(attempt.photo));
	const Result result = check_in(fixture, attempt);
	CHECK(result.has_value());
	CHECK(fixture.tables->rows.photos.size() == 1);
	if (!result || fixture.tables->rows.photos.empty()) return;
	CHECK(fixture.tables->rows.photos.front() == (StoredColumns{{"photo_sha256", hash}, {"user_id", "user-alice"},
		{"exif_taken_at", std::to_string(kNow)}, {"result", "accepted"}, {"distance_m", "20"},
		{"attendance_id", result->attendance_id}, {"created_at", std::to_string(kNow)}}));
	CHECK(fixture.tables->rows.attendance.front().record.nonce == "gps:" + hash);
}

AEDILIS_TEST(gps_checkin_accepts_heic) {
	const CheckinFixture fixture;
	Attempt attempt;
	attempt.photo = build_heic({exif_date_time(kNow), "", std::nullopt});
	attempt.input.photo_type = exif::PhotoType::Heic;
	CHECK(check_in(fixture, attempt).has_value());
}

AEDILIS_TEST(gps_checkin_matches_a_reservation) {
	CheckinFixture fixture;
	fixture.reserve("booking", {kNow - 60'000, kNow + 3'600'000});
	const Result result = check_in(fixture, {});
	CHECK(result && result->reservation_id == "booking");
}

AEDILIS_TEST(gps_checkin_ignores_the_least_assurance_of_the_site) {
	CheckinFixture fixture;
	fixture.services.policy.min_assurance = Assurance::Manual;
	CHECK(check_in(fixture, {}).has_value());
}

AEDILIS_TEST(gps_checkin_needs_a_genuine_statement) {
	const CheckinFixture fixture;
	CHECK(is_refused(check_in_with_statement(fixture, "garbage"), GpsRefusal::StatementInvalid));
	CHECK(is_refused(check_in_with_statement(fixture, GatewaySigner().sign(statement_claims())),
		GpsRefusal::StatementInvalid));
	const auto refusal_with = [&fixture](std::string name, Json value) {
		return check_in_with_statement(fixture, fixture.gateway.sign(statement_with(std::move(name), std::move(value))));
	};
	CHECK(is_refused(refusal_with("purpose", "attendance"), GpsRefusal::StatementInvalid));
	CHECK(is_refused(refusal_with("lanId", "unknown-lan"), GpsRefusal::UnknownGateway));
	CHECK(is_refused(refusal_with("facilityId", "room-999"), GpsRefusal::FacilityMismatch));
	CHECK(is_refused(refusal_with("issuedAt", kNow - 900'001), GpsRefusal::StatementStale));
	CHECK(is_refused(refusal_with("issuedAt", kNow + 900'001), GpsRefusal::StatementStale));
	CHECK(fixture.tables->rows.attendance.empty());
	CHECK(refusal_with("issuedAt", kNow - 900'000).has_value());
}

AEDILIS_TEST(gps_checkin_needs_an_accurate_place_near_the_facility) {
	const auto result_at = [](double metres, double accuracy_m) {
		const CheckinFixture fixture;
		Attempt attempt;
		attempt.input.place = north_of_place(metres);
		attempt.input.accuracy_m = accuracy_m;
		return check_in(fixture, std::move(attempt));
	};
	CHECK(result_at(0, 100).has_value());
	CHECK(is_refused(result_at(0, 100.5), GpsRefusal::AccuracyTooLow));
	CHECK(result_at(59.9, 10).has_value());
	CHECK(is_refused(result_at(60.1, 10), GpsRefusal::OutOfRange));
}

AEDILIS_TEST(gps_checkin_needs_a_recent_measurement) {
	const auto result_at = [](std::int64_t measured_at) {
		const CheckinFixture fixture;
		Attempt attempt;
		attempt.input.measured_at = static_cast<double>(measured_at);
		return check_in(fixture, std::move(attempt));
	};
	CHECK(result_at(kNow - 300'000).has_value());
	CHECK(is_refused(result_at(kNow + 300'001), GpsRefusal::InvalidInput));
}

AEDILIS_TEST(gps_checkin_needs_the_time_in_the_photo) {
	const CheckinFixture fixture;
	CHECK(is_refused(check_in_with_photo(fixture, build_jpeg(std::nullopt)), GpsRefusal::ExifMissing));
	CHECK(is_refused(check_in_with_photo(fixture, build_jpeg(ExifSpec{"", "", kPlace})), GpsRefusal::ExifMissing));
	CHECK(is_refused(check_in_with_photo(fixture, photo_taken_at(kNow - 660'000)), GpsRefusal::ExifTimeOutOfWindow));
	CHECK(check_in_with_photo(fixture, photo_taken_at(kNow - 600'000)).has_value());
}

AEDILIS_TEST(gps_checkin_uses_the_offset_in_the_photo) {
	const CheckinFixture fixture;
	const std::string utc_time = exif_date_time(kNow, 0);
	CHECK(is_refused(check_in_with_photo(fixture, build_jpeg(ExifSpec{utc_time, "", std::nullopt})),
		GpsRefusal::ExifTimeOutOfWindow));
	CHECK(check_in_with_photo(fixture, build_jpeg(ExifSpec{utc_time, "+00:00", std::nullopt})).has_value());
}

AEDILIS_TEST(gps_checkin_refuses_a_photo_from_elsewhere) {
	const CheckinFixture fixture;
	CHECK(is_refused(check_in_with_photo(fixture, photo_taken_at(kNow, north_of_place(500))),
		GpsRefusal::ExifLocationOutOfRange));
}

AEDILIS_TEST(gps_checkin_photo_counts_once) {
	const CheckinFixture fixture;
	const std::string photo = photo_taken_at(kNow);
	CHECK(check_in_with_photo(fixture, photo).has_value());
	CHECK(is_refused(check_in_with_photo(fixture, photo, "user-bob"), GpsRefusal::PhotoReused));
	// Another file with the same time is the same moment for the same person, but not for somebody else.
	CHECK(is_refused(check_in_with_photo(fixture, photo_taken_at(kNow)), GpsRefusal::PhotoReused));
	CHECK(check_in_with_photo(fixture, photo_taken_at(kNow), "user-bob").has_value());
	CHECK(fixture.tables->rows.attendance.size() == 2);
	CHECK(fixture.events.size() == 2);
}

// Two requests with photos of the same moment may both pass the check before the transaction.
AEDILIS_TEST(gps_checkin_that_loses_a_race_leaves_no_attendance) {
	const CheckinFixture fixture;
	fixture.tables->before_transaction = [&fixture] {
		fixture.tables->rows.photos.push_back({{"photo_sha256", "other"}, {"user_id", "user-alice"},
			{"exif_taken_at", std::to_string(kNow)}, {"attendance_id", "other"}});
	};
	CHECK(is_refused(check_in(fixture, {}), GpsRefusal::PhotoReused));
	CHECK(fixture.tables->rows.attendance.empty());
	CHECK(fixture.tables->rows.photos.size() == 1);
	CHECK(fixture.events.empty());
}
