#pragma once
// The student profile GLab keeps in Cernere, read through the project connection (auth.md §4.3, §7.7).
#include <optional>
#include <string>

#include "cernere/project_requests.hpp"
#include "portus/json.hpp"

namespace aedilis::cernere {

struct VantanUserProfile {
	std::string department_name;
	double grade = 0;
	std::string name;
	std::optional<std::string> desired_job;

	[[nodiscard]] bool operator==(const VantanUserProfile&) const = default;
};

// nullopt when columns is not an object or all four columns are null or missing. Other missing or unexpected values
// become "", 0 or nullopt; grade also accepts a numeric string as JavaScript's Number() does.
[[nodiscard]] std::optional<VantanUserProfile> translate_vantan_profile(const portus::Json& columns);

// The profile of a Cernere user, or nullopt when none has been entered. Throws ProjectRequestError when Cernere did
// not answer, and for a blank user_id.
[[nodiscard]] std::optional<VantanUserProfile> get_vantan_user_profile(const ProjectRequest& request,
	const std::string& user_id);

}
