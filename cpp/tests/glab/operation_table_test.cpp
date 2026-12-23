// Which requests GLab may delegate (glab.md §2.4–§2.6, §7.1–§7.4).
#include "glab/operation_table.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>

#include "meetings/meeting_routes.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::glab;
using enum aedilis::cernere::ServiceOperationRisk;

constexpr std::string_view kId = "0f8fad5b-d9cb-469f-a165-70867728950e";

struct Expected {
	std::string_view method;
	std::string_view path;	// {id} stands for kId
	std::string_view action;
	aedilis::cernere::ServiceOperationRisk risk;
	GroupStatement groups;
	std::size_t max_body_bytes;
	bool needs_owner = false;
};

constexpr auto kUnused = GroupStatement::Unused;
constexpr auto kOptional = GroupStatement::Optional;
constexpr auto kRequired = GroupStatement::Required;

constexpr std::array<Expected, 25> kExpected = {{
	{"GET", "/facilities", "facility.list", Read, kUnused, 0},
	{"GET", "/facilities/room", "facility.read", Read, kUnused, 0},
	{"GET", "/reservations/capabilities", "reservation.capabilities", Read, kUnused, 0},
	{"GET", "/reservations", "reservations.list", SensitiveRead, kOptional, 0},
	{"GET", "/reservations/mine", "reservations.own", SensitiveRead, kOptional, 0},
	{"POST", "/reservations", "reservations.create", Important, kOptional, 65536},
	{"PATCH", "/reservations/{id}", "reservations.update", Important, kOptional, 65536},
	{"DELETE", "/reservations/{id}", "reservations.delete", Important, kOptional, 0},
	{"GET", "/meetings", "meetings.list.read", SensitiveRead, kRequired, 0},
	{"GET", "/meetings/mine", "meetings.mine.read", SensitiveRead, kRequired, 0},
	{"POST", "/meetings", "meetings.create", Important, kRequired, 65536},
	{"GET", "/meetings/{id}", "meetings.read", SensitiveRead, kRequired, 0},
	{"PATCH", "/meetings/{id}", "meetings.update", Important, kRequired, 65536, true},
	{"DELETE", "/meetings/{id}", "meetings.cancel", Important, kRequired, 65536, true},
	{"POST", "/meetings/{id}/finalize", "meetings.finalize", Important, kRequired, 65536, true},
	{"POST", "/meetings/{id}/responses", "meetings.response.create", Important, kRequired, 65536},
	{"PATCH", "/meetings/{id}/responses/{id}", "meetings.response.update", Important, kRequired, 65536},
	{"POST", "/meetings/{id}/glab-event/finalize", "meetings.glab-event.finalize", Important, kRequired, 65536, true},
	{"POST", "/meetings/{id}/glab-event/cancel", "meetings.glab-event.cancel", Important, kRequired, 65536, true},
	{"GET", "/meet/status", "meet.status.read", SensitiveRead, kRequired, 0},
	{"POST", "/meet/oauth/start", "meet.oauth.start", Important, kRequired, 8192},
	{"POST", "/meet/oauth/complete", "meet.oauth.complete", Important, kRequired, 8192},
	{"POST", "/meet/external/glab-event/12", "meet.external.create", Important, kRequired, 8192},
	{"GET", "/meet/{id}", "meet.read", SensitiveRead, kRequired, 0},
	{"POST", "/meet/{id}", "meet.create", Important, kRequired, 8192, true},
}};

std::string full_path(std::string_view path) {
	constexpr std::string_view kVariable = "{id}";
	std::string full = std::string(kGlabPath) + std::string(path);
	for (std::size_t at = full.find(kVariable); at != std::string::npos; at = full.find(kVariable)) {
		full.replace(at, kVariable.size(), kId);
	}
	return full;
}

bool is_classified(std::string_view method, std::string_view path) {
	return find_operation(method, full_path(path)) != nullptr;
}

}

AEDILIS_TEST(glab_may_delegate_exactly_these_operations) {
	CHECK(glab_operations().size() == kExpected.size());
	for (const Expected& expected : kExpected) {
		const GlabOperation* const found = find_operation(expected.method, full_path(expected.path));
		if (!found) {
			aedilis::testing::report_failure(__FILE__, __LINE__, expected.action);
			continue;
		}
		CHECK(found->action == expected.action);
		CHECK(found->risk == expected.risk);
		CHECK(found->groups == expected.groups);
		CHECK(found->max_body_bytes == expected.max_body_bytes);
		CHECK(found->needs_owner == expected.needs_owner);
	}
}

AEDILIS_TEST(glab_delegates_no_other_method) {
	for (const Expected& expected : kExpected) {
		for (const std::string_view method : {"HEAD", "PUT", "OPTIONS", "get"}) CHECK(!is_classified(method, expected.path));
	}
	CHECK(!is_classified("GET", "/reservations/{id}"));
	CHECK(!is_classified("DELETE", "/meetings/{id}/responses/{id}"));
	CHECK(!is_classified("GET", "/meet/external/glab-event/12"));
	CHECK(!is_classified("POST", "/facilities/room/overlap"));
}

AEDILIS_TEST(glab_paths_are_exact) {
	for (const std::string_view path : {"", "/", "/unknown", "/facilities/", "/facilities/a/b", "/reservations/",
			 "/reservations/public", "/meetings/", "/meetings/mine/", "/meetings/config", "/meetings/facilities",
			 "/meetings/session", "/meetings/not-an-id", "/meet", "/meet/", "/meet/status/", "/meet/oauth/callback"}) {
		CHECK(!is_classified("GET", path));
	}
	CHECK(!is_classified("POST", "/meetings/not-an-id/finalize"));
	CHECK(!is_classified("POST", "/meetings/{id}/discord-handoff"));
	CHECK(find_operation("GET", "/api/facilities") == nullptr);
	CHECK(find_operation("GET", "/api/integrations/glabx/facilities") == nullptr);
	// A path is compared as it was sent.
	CHECK(!is_classified("GET", "/reservations/%6Dine"));
	CHECK(is_classified("GET", "/facilities/%E5%AE%A4"));
}

AEDILIS_TEST(glab_ids_have_a_form) {
	const std::string dashes(36, '-');
	CHECK(is_classified("PATCH", "/reservations/" + dashes));
	CHECK(is_classified("PATCH", "/reservations/0F8FAD5B-d9cb-469f-a165-70867728950e"));
	CHECK(!is_classified("PATCH", "/reservations/" + dashes + "-"));
	CHECK(!is_classified("PATCH", "/reservations/0g8fad5b-d9cb-469f-a165-70867728950e"));
	CHECK(is_classified("POST", "/meet/external/glab-event/1"));
	CHECK(is_classified("POST", "/meet/external/glab-event/1234567890123456"));
	for (const std::string_view path : {"/meet/external/glab-event/0", "/meet/external/glab-event/01",
			 "/meet/external/glab-event/12345678901234567", "/meet/external/glab-event/1a",
			 "/meet/external/glab-event/", "/meet/external/meeting/1"}) {
		CHECK(!is_classified("POST", path));
	}
}

// What GLab delegates for a meeting is done by the handler of the direct API.
AEDILIS_TEST(delegated_meeting_operations_have_a_direct_route) {
	constexpr std::string_view kMeetings = "/meetings";
	for (const GlabOperation& operation : glab_operations()) {
		const std::string_view path = operation.path;
		if (!path.starts_with(kMeetings)) continue;
		CHECK(std::ranges::any_of(aedilis::meetings::meeting_route_table(), [&](const auto& route) {
			return std::string_view(route.method) == operation.method && path.substr(kMeetings.size()) == route.path;
		}));
	}
}
