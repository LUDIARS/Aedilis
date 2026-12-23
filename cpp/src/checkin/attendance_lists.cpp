#include "checkin/attendance_lists.hpp"

#include <cmath>
#include <cstdint>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "checkin/attendance_store.hpp"
#include "checkin/policy_summary.hpp"
#include "checkin/student_profiles.hpp"
#include "http/node_reply.hpp"

namespace aedilis::checkin {

namespace {

// 2^63: the first number above int8, which a double holds exactly.
constexpr double kInt8End = 9'223'372'036'854'775'808.0;

std::optional<std::int64_t> time_parameter(const portus::RequestContext& ctx, std::string_view name) {
	const std::optional<std::string> text = ctx.query_first(name);
	const std::optional<double> number = text ? portus::js_number(*text) : std::nullopt;
	if (!number || !std::isfinite(*number)) return std::nullopt;
	if (std::trunc(*number) != *number || *number < -kInt8End || *number >= kInt8End) {
		throw std::range_error("time parameter is not an int8");
	}
	return static_cast<std::int64_t>(*number);
}

AttendanceFilter requested_filter(const portus::RequestContext& ctx) {
	AttendanceFilter filter;
	filter.facility_id = ctx.query_first("facility");
	if (filter.facility_id && filter.facility_id->empty()) filter.facility_id.reset();
	filter.from = time_parameter(ctx, "from");
	filter.to = time_parameter(ctx, "to");
	return filter;
}

portus::Json profile_json(const cernere::VantanUserProfile& profile) {
	return portus::Json::object({
		{"departmentName", profile.department_name},
		{"grade", profile.grade},
		{"name", profile.name},
		{"desiredJob", profile.desired_job ? portus::Json(*profile.desired_job) : portus::Json()},
	});
}

StudentProfiles profiles_of(const CheckinServices& services, const std::vector<persistence::Row>& rows) {
	std::set<std::string> user_ids;
	for (const persistence::Row& row : rows) user_ids.insert(row.text("user_id"));
	return find_student_profiles(services.ask_cernere, user_ids, services.log);
}

}

auth::AuthenticatedHandler list_own_attendance(std::shared_ptr<persistence::SqlSession> database) {
	return [database = std::move(database)](portus::RequestContext&, const auth::AuthIdentity& caller) {
		portus::Json items = portus::Json::array();
		for (const persistence::Row& row : list_attendance_of(*database, caller.user_id)) items.push_back(row.to_json());
		return http::json_reply(portus::Json::object({{"items", std::move(items)}}));
	};
}

auth::AuthenticatedHandler list_all_attendance(CheckinServices services) {
	return [services = std::move(services)](portus::RequestContext& ctx, const auth::AuthIdentity&) {
		const std::vector<persistence::Row> rows = list_attendance(*services.database, requested_filter(ctx));
		const StudentProfiles profiles = profiles_of(services, rows);
		portus::Json items = portus::Json::array();
		for (const persistence::Row& row : rows) {
			portus::Json item = row.to_json();
			const auto profile = profiles.find(row.text("user_id"));
			item.set("vantanProfile", profile == profiles.end() ? portus::Json() : profile_json(profile->second));
			items.push_back(std::move(item));
		}
		return http::json_reply(portus::Json::object({
			{"items", std::move(items)},
			{"policy", attendance_policy_summary(*services.database, services.policy.passkey_streak_warning)},
		}));
	};
}

}
