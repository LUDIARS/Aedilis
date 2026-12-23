#pragma once
// The facility master in a JSON file (LocalFacilitySource, reservation.md §7 P3). It is read once at startup.
#include <filesystem>

#include "facility/facility.hpp"
#include "portus/log.hpp"

namespace aedilis::facility {

class LocalFacilitySource final : public FacilitySource {
public:
	// Of entries with the same ID the last one counts, at the place of the first.
	explicit LocalFacilitySource(std::vector<Facility> facilities);

	[[nodiscard]] std::string_view source_name() const noexcept override { return "local"; }
	[[nodiscard]] std::vector<Facility> list() const override { return facilities_; }
	[[nodiscard]] std::optional<Facility> find(std::string_view id) const override;

private:
	std::vector<Facility> facilities_;
};

// The master at path. A missing, unreadable, invalid or oversized file is logged and gives an empty master: the
// service starts anyway, as Node does.
[[nodiscard]] LocalFacilitySource load_local_facilities(const std::filesystem::path& path, const portus::Logger& log);

}
