#include "meetings/operation_policy.hpp"

#include <algorithm>
#include <array>
#include <cstddef>

#include "meetings/meeting_refusal.hpp"

namespace aedilis::meetings {

namespace {

using cernere::ServiceOperationRisk;

struct FixedOperation {
	std::string_view method;
	std::string_view path;
	std::string_view action;
	ServiceOperationRisk risk;
};

constexpr std::array<FixedOperation, 9> kFixedOperations = {{
	{"GET", "/facilities", "meetings.facilities.read", ServiceOperationRisk::Read},
	{"POST", "/session", "meetings.session.ensure", ServiceOperationRisk::Important},
	{"POST", "/session/link", "meetings.session.link", ServiceOperationRisk::Important},
	{"POST", "/session/notifications", "meetings.notifications.update", ServiceOperationRisk::Important},
	{"GET", "/session/notifications", "meetings.notifications.read", ServiceOperationRisk::SensitiveRead},
	{"POST", "/session/notifications/retry", "meetings.notifications.retry", ServiceOperationRisk::Important},
	{"GET", "/mine", "meetings.mine.read", ServiceOperationRisk::SensitiveRead},
	{"GET", "/", "meetings.list.read", ServiceOperationRisk::SensitiveRead},
	{"POST", "/", "meetings.create", ServiceOperationRisk::Important},
}};

// Operations on one meeting: "/{id}", "/{id}/finalize", "/{id}/responses" or "/{id}/responses/{response}".
struct MeetingPathOperation {
	std::string_view method;
	std::string_view kind;	// the second segment, "" without one
	bool has_response_id;
	std::string_view action;
	bool needs_owner;
};

constexpr std::array<MeetingPathOperation, 7> kMeetingOperations = {{
	{"GET", "", false, "meetings.read", false},
	{"PATCH", "", false, "meetings.update", true},
	{"DELETE", "", false, "meetings.cancel", true},
	{"POST", "finalize", false, "meetings.finalize", true},
	{"POST", "responses", false, "meetings.response.create", false},
	{"PATCH", "responses", true, "meetings.response.update", false},
	{"DELETE", "responses", true, "meetings.response.delete", false},
}};

// "/a/b/c" as its segments. nullopt for another number of them or an empty one.
struct MeetingPath {
	std::string_view meeting_id;
	std::string_view kind;
	std::string_view response_id;
};

std::optional<MeetingPath> split_meeting_path(std::string_view path) {
	std::array<std::string_view, 3> segments;
	std::size_t count = 0;
	while (!path.empty()) {
		if (path.front() != '/' || count == segments.size()) return std::nullopt;
		path.remove_prefix(1);
		const std::string_view segment = path.substr(0, path.find('/'));
		if (segment.empty()) return std::nullopt;
		segments[count++] = segment;
		path.remove_prefix(segment.size());
	}
	if (count == 0) return std::nullopt;
	return MeetingPath{segments[0], segments[1], segments[2]};
}

}

MeetingOperation meeting_operation(std::string_view method, std::string_view path) {
	const auto fixed = std::ranges::find_if(kFixedOperations,
		[&](const FixedOperation& known) { return known.method == method && known.path == path; });
	if (fixed != kFixedOperations.end()) return {.action = std::string(fixed->action), .risk = fixed->risk};

	if (const std::optional<MeetingPath> parts = split_meeting_path(path)) {
		const auto found = std::ranges::find_if(kMeetingOperations, [&](const MeetingPathOperation& known) {
			return known.method == method && known.kind == parts->kind
				&& known.has_response_id == !parts->response_id.empty();
		});
		if (found != kMeetingOperations.end()) {
			return {.action = std::string(found->action),
				.risk = method == "GET" ? ServiceOperationRisk::SensitiveRead : ServiceOperationRisk::Important,
				.meeting_id = std::string(parts->meeting_id),
				.response_id = std::string(parts->response_id),
				.needs_owner = found->needs_owner};
		}
	}
	throw MeetingRefusal(403, "許可された操作ではありません");
}

}
