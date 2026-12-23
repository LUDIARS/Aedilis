#include "checkin/gps_checkin.hpp"

#include <cmath>
#include <exception>
#include <optional>
#include <string_view>
#include <utility>

#include "checkin/attendance_store.hpp"
#include "checkin/exif/taken_at.hpp"
#include "checkin/gateway_registry.hpp"
#include "checkin/gps_photo_store.hpp"
#include "checkin/location_statement.hpp"
#include "portus/crypto.hpp"
#include "reservation/reservation_store.hpp"

namespace aedilis::checkin {

namespace {

constexpr double kStatementFreshnessMs = 15 * 60'000;
constexpr double kMaxAccuracyM = 100;
constexpr double kMeasurementWindowMs = 5 * 60'000;
constexpr double kPhotoWindowMs = 10 * 60'000;
// For cameras that do not write an offset: the time zone of the facilities, Asia/Tokyo.
constexpr std::string_view kFacilityUtcOffset = "+09:00";
// Keeps a photo's hash apart from the nonces of attestations.
constexpr std::string_view kNoncePrefix = "gps:";

// Takes back the attendance when another request used the photo after the check before the transaction.
class PhotoUsedMeanwhile : public std::exception {};

bool is_within(double time_ms, std::int64_t now_ms, double window_ms) noexcept {
	return std::abs(static_cast<double>(now_ms) - time_ms) <= window_ms;
}

// One decimal place, halves upwards as Math.round does.
double rounded_to_tenths(double value) noexcept {
	const double tenths = value * 10;
	const double whole = std::floor(tenths);
	return (tenths - whole >= 0.5 ? whole + 1 : whole) / 10;
}

// The statement when the gateway it names signed it for its own facility.
std::expected<LocationStatement, GpsRefusal> genuine_statement(persistence::SqlSession& database,
	std::string_view token) {
	const std::optional<LocationStatement> claimed = unverified_location_statement(token);
	if (!claimed) return std::unexpected(GpsRefusal::StatementInvalid);
	const std::optional<Gateway> gateway = find_gateway(database, claimed->lan_id);
	if (!gateway) return std::unexpected(GpsRefusal::UnknownGateway);
	std::optional<LocationStatement> statement = verified_location_statement(token, gateway->public_key_pem);
	if (!statement) return std::unexpected(GpsRefusal::StatementInvalid);
	if (statement->facility_id != gateway->facility_id) return std::unexpected(GpsRefusal::FacilityMismatch);
	return std::move(*statement);
}

// How far the phone is from the facility, when it is near enough.
std::expected<double, GpsRefusal> accepted_distance(const LocationStatement& statement, const GpsInput& input,
	std::int64_t now_ms) {
	if (!is_within(statement.issued_at, now_ms, kStatementFreshnessMs)) {
		return std::unexpected(GpsRefusal::StatementStale);
	}
	if (input.accuracy_m > kMaxAccuracyM) return std::unexpected(GpsRefusal::AccuracyTooLow);
	const double distance = distance_m(statement.place, input.place);
	if (distance > statement.radius_m + input.accuracy_m) return std::unexpected(GpsRefusal::OutOfRange);
	if (!is_within(input.measured_at, now_ms, kMeasurementWindowMs)) return std::unexpected(GpsRefusal::InvalidInput);
	return distance;
}

// When the photo was taken, when that was just now and, as far as the photo tells, here.
std::expected<std::int64_t, GpsRefusal> accepted_photo_time(const LocationStatement& statement, const GpsInput& input,
	std::int64_t now_ms) {
	const exif::ExifFields fields = exif::read_photo_exif(input.photo_type, input.photo);
	const std::optional<std::int64_t> taken_at = exif::taken_at_ms(fields, kFacilityUtcOffset);
	if (!taken_at) return std::unexpected(GpsRefusal::ExifMissing);
	if (!is_within(static_cast<double>(*taken_at), now_ms, kPhotoWindowMs)) {
		return std::unexpected(GpsRefusal::ExifTimeOutOfWindow);
	}
	if (fields.place && distance_m(statement.place, *fields.place) > statement.radius_m + input.accuracy_m) {
		return std::unexpected(GpsRefusal::ExifLocationOutOfRange);
	}
	return *taken_at;
}

// Store the attendance and the use of the photo together. nullopt, without a change, when the photo is used already.
std::optional<std::string> record(persistence::SqlSession& database, const NewAttendance& attendance,
	const GpsPhoto& photo, double distance, std::int64_t now_ms) {
	try {
		return database.transact([&](persistence::SqlSession& session) {
			std::optional<std::string> id = insert_attendance(session, attendance, now_ms);
			if (id && !insert_used_photo(session, photo, rounded_to_tenths(distance), *id, now_ms)) {
				throw PhotoUsedMeanwhile();
			}
			return id;
		});
	} catch (const PhotoUsedMeanwhile&) {
		return std::nullopt;
	}
}

}

std::expected<CheckedIn, GpsRefusal> process_gps_checkin(const CheckinServices& services, const GpsInput& input,
	const std::string& user_id, std::int64_t now_ms) {
	persistence::SqlSession& database = *services.database;
	const std::expected<LocationStatement, GpsRefusal> statement =
		genuine_statement(database, input.location_statement);
	if (!statement) return std::unexpected(statement.error());
	const std::expected<double, GpsRefusal> distance = accepted_distance(*statement, input, now_ms);
	if (!distance) return std::unexpected(distance.error());
	const std::expected<std::int64_t, GpsRefusal> taken_at = accepted_photo_time(*statement, input, now_ms);
	if (!taken_at) return std::unexpected(taken_at.error());

	const GpsPhoto photo{.sha256 = portus::hex(portus::sha256(input.photo)), .user_id = user_id, .taken_at = *taken_at};
	if (is_photo_used(database, photo)) return std::unexpected(GpsRefusal::PhotoReused);
	const NewAttendance attendance{
		.user_id = user_id,
		.facility_id = statement->facility_id,
		.lan_id = statement->lan_id,
		.checked_in_at = now_ms,
		.reservation_id =
			reservation::find_confirmed_reservation_id(database, user_id, statement->facility_id, now_ms),
		.nonce = std::string(kNoncePrefix) + photo.sha256,
		.method = CheckinMethod::Gps,
		.assurance = Assurance::Low,
	};
	const std::optional<std::string> id = record(database, attendance, photo, *distance, now_ms);
	if (!id) return std::unexpected(GpsRefusal::PhotoReused);
	services.notify({.user_id = user_id, .facility_id = attendance.facility_id, .checked_in_at = now_ms,
		.reservation_id = attendance.reservation_id});
	return CheckedIn{.attendance_id = *id, .reservation_id = attendance.reservation_id};
}

}
