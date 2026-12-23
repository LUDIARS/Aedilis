#include "facility/local_facility_source.hpp"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <utility>

#include "facility/facility_json.hpp"
#include "http/external_json.hpp"
#include "portus/text.hpp"
#include "runtime/small_file.hpp"
#include "runtime/utf8_path.hpp"

namespace aedilis::facility {

namespace {

constexpr std::size_t kMaxMasterBytes = 1024 * 1024;
// Invalid UTF-8 becomes U+FFFD, so the decoded text can be longer than the file.
constexpr http::JsonLimits kMasterLimits{.max_bytes = 3 * kMaxMasterBytes, .max_values = 65536, .max_depth = 64};

std::vector<Facility> read_facility_file(const std::filesystem::path& path) {
	// A byte order mark stays and is a syntax error, as with JSON.parse(readFileSync(path, 'utf-8')).
	const std::string text = portus::utf8_decode_lossy(runtime::read_small_file(path, kMaxMasterBytes), false);
	return read_facilities(http::parse_external_json(text, kMasterLimits));
}

}

LocalFacilitySource::LocalFacilitySource(std::vector<Facility> facilities) {
	for (Facility& facility : facilities) {
		const auto known = std::ranges::find(facilities_, facility.id, &Facility::id);
		if (known == facilities_.end()) {
			facilities_.push_back(std::move(facility));
		} else {
			*known = std::move(facility);
		}
	}
}

std::optional<Facility> LocalFacilitySource::find(std::string_view id) const {
	const auto found = std::ranges::find(facilities_, id, &Facility::id);
	if (found == facilities_.end()) return std::nullopt;
	return *found;
}

LocalFacilitySource load_local_facilities(const std::filesystem::path& path, const portus::Logger& log) {
	const std::string shown_path = runtime::path_to_utf8(path);
	std::vector<Facility> facilities;
	try {
		facilities = read_facility_file(path);
		log.info("[facility] LocalFacilitySource: " + std::to_string(facilities.size()) + " 件 (" + shown_path + ")");
	} catch (const std::runtime_error& error) {
		log.warn("[facility] 施設マスタ JSON を読めません (" + shown_path + "): " + error.what() + " — 空で起動");
	}
	return LocalFacilitySource(std::move(facilities));
}

}
