#pragma once
// A facility as its master describes it, and where masters come from (server/facility/source.ts). Aedilis does not own
// this data: a reservation only refers to a facility's ID.
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aedilis::facility {

struct Facility {
	std::string id;
	std::string name;
	std::optional<std::string> location;
	std::optional<double> capacity;
	std::optional<std::vector<std::string>> equipment;
	// Whether bookings may overlap when the facility is seen for the first time. After that the value in
	// facility_cache counts, which an administrator can change.
	bool allows_overlap = false;

	[[nodiscard]] bool operator==(const Facility&) const = default;
};

// Thread-safety: implementations are thread-safe.
class FacilitySource {
public:
	virtual ~FacilitySource() = default;

	// Stored in facility_cache.source.
	[[nodiscard]] virtual std::string_view source_name() const noexcept = 0;
	[[nodiscard]] virtual std::vector<Facility> list() const = 0;
	// IDs are compared exactly.
	[[nodiscard]] virtual std::optional<Facility> find(std::string_view id) const = 0;
};

}
