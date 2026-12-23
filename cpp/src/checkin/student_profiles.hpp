#pragma once
// The GLab profiles shown next to the attendance records (fetchVantanProfiles, checkin.md §4.2).
#include <chrono>
#include <cstddef>
#include <map>
#include <set>
#include <string>

#include "cernere/project_requests.hpp"
#include "cernere/vantan_profile.hpp"
#include "portus/log.hpp"

namespace aedilis::checkin {

using StudentProfiles = std::map<std::string, cernere::VantanUserProfile, std::less<>>;

struct ProfileLookupLimits {
	std::size_t max_concurrent = 16;
	std::chrono::milliseconds time_to_start{10000};	// no lookup starts later than this after the first
};

// The profiles of the people who have one. Cernere is asked for several at a time. A failure is logged as a warning
// and leaves that person out, so a list never fails because of Cernere. Blocks until all answers are in.
[[nodiscard]] StudentProfiles find_student_profiles(const cernere::ProjectRequest& ask_cernere,
	const std::set<std::string>& user_ids, const portus::Logger& log, const ProfileLookupLimits& limits = {});

}
