#include "cernere/vantan_profile.hpp"

#include <cmath>

#include "portus/text.hpp"

namespace aedilis::cernere {

namespace {

double read_grade(const portus::Json& value) {
	if (value.is_number()) return value.as_number();
	// Number("") is 0, which is also the value for an unreadable grade.
	const std::optional<double> number = portus::js_number(value.as_string());
	return number && std::isfinite(*number) ? *number : 0;
}

}

std::optional<VantanUserProfile> translate_vantan_profile(const portus::Json& columns) {
	const portus::Json& department = columns.at("department_name");
	const portus::Json& grade = columns.at("grade");
	const portus::Json& name = columns.at("name");
	const portus::Json& desired_job = columns.at("desired_job");
	if (department.is_null() && grade.is_null() && name.is_null() && desired_job.is_null()) return std::nullopt;
	VantanUserProfile profile;
	profile.department_name = department.as_string();
	profile.grade = read_grade(grade);
	profile.name = name.as_string();
	if (desired_job.is_string()) profile.desired_job = desired_job.as_string();
	return profile;
}

std::optional<VantanUserProfile> get_vantan_user_profile(const ProjectRequest& request, const std::string& user_id) {
	if (portus::ecma_trim(user_id).empty()) {
		throw ProjectRequestError("getVantanUserProfile: userId is required");
	}
	return translate_vantan_profile(request("managed_project", "get_user_data", portus::Json::object({
		{"userId", user_id},
		{"targetProjectKey", "glab"},
		{"columns", portus::Json::array({"department_name", "grade", "name", "desired_job"})},
	})));
}

}
