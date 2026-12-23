#include "checkin/gps_input.hpp"

#include <cmath>
#include <cstdint>
#include <optional>

#include "lorica/input_budget.hpp"
#include "portus/http_multipart.hpp"
#include "runtime/body_limits.hpp"

namespace aedilis::checkin {

namespace {

constexpr std::size_t kMaxParts = 16;
constexpr std::size_t kMaxPartHeaderBytes = 8 * 1024;
constexpr std::size_t kMaxFieldBytes = 64 * 1024;
constexpr std::size_t kMaxAllocationsPerPart = 5;

// Empty when the body is not the form: also for another Content-Type, for which Hono gives an empty form.
portus::MultipartForm read_form(std::string_view content_type, std::string_view body) {
	const portus::MultipartLimits limits{
		.max_body_bytes = runtime::kGpsPhotoBodyBytes,
		.max_parts = kMaxParts,
		.max_part_header_bytes = kMaxPartHeaderBytes,
		.max_field_bytes = kMaxFieldBytes,
		// A photo that is too large is refused after the other fields have been checked, as in Node.
		.max_file_bytes = runtime::kGpsPhotoBodyBytes,
	};
	lorica::input_budget budget({
		.bytes = kMaxParts * (kMaxPartHeaderBytes + kMaxFieldBytes),
		.elements = kMaxParts,
		.allocations = kMaxParts * kMaxAllocationsPerPart,
		.depth = 1,
	});
	return portus::parse_multipart_form_data(content_type, body, limits, budget).form;
}

// The trimmed value, "" when the field is missing, blank or a file.
std::string_view field(const portus::MultipartForm& form, const std::string& name) {
	const auto found = form.fields.find(name);
	return found == form.fields.end() ? std::string_view() : portus::ecma_trim(found->second);
}

std::optional<double> number_field(const portus::MultipartForm& form, const std::string& name) {
	const std::string_view text = field(form, name);
	const std::optional<double> number = text.empty() ? std::nullopt : portus::js_number(text);
	return number && std::isfinite(*number) ? number : std::nullopt;
}

std::optional<double> time_field(const portus::MultipartForm& form, const std::string& name,
	const portus::LocalTimeToUtc& local_to_utc) {
	if (const std::optional<double> number = number_field(form, name)) return number;
	const std::optional<std::int64_t> time = portus::parse_iso8601_ms(field(form, name), local_to_utc);
	if (!time) return std::nullopt;
	return static_cast<double>(*time);
}

std::optional<exif::PhotoType> photo_type_from(std::string_view content_type) noexcept {
	if (content_type == "image/jpeg") return exif::PhotoType::Jpeg;
	if (content_type == "image/heic") return exif::PhotoType::Heic;
	return std::nullopt;
}

}

std::expected<GpsInput, GpsRefusal> read_gps_input(std::string_view content_type, std::string_view body,
	const portus::LocalTimeToUtc& local_to_utc) {
	const portus::MultipartForm form = read_form(content_type, body);
	GpsInput input;
	input.location_statement = field(form, "locationStatement");
	const std::optional<double> lat = number_field(form, "lat");
	const std::optional<double> lon = number_field(form, "lon");
	const std::optional<double> accuracy_m = number_field(form, "accuracyM");
	const std::optional<double> measured_at = time_field(form, "positionAt", local_to_utc);
	const auto photo = form.files.find("photo");
	if (input.location_statement.empty() || !lat || std::abs(*lat) > kMaxLatitude || !lon
		|| std::abs(*lon) > kMaxLongitude || !accuracy_m || *accuracy_m <= 0 || !measured_at
		|| photo == form.files.end()) {
		return std::unexpected(GpsRefusal::InvalidInput);
	}
	input.place = {.lat = *lat, .lon = *lon};
	input.accuracy_m = *accuracy_m;
	input.measured_at = *measured_at;
	input.photo = body.substr(photo->second.offset, photo->second.length);
	const std::optional<exif::PhotoType> type = photo_type_from(photo->second.content_type);
	if (!type || input.photo.size() > kMaxPhotoBytes || !exif::has_signature_of(*type, input.photo)) {
		return std::unexpected(GpsRefusal::PhotoInvalid);
	}
	input.photo_type = *type;
	return input;
}

}
