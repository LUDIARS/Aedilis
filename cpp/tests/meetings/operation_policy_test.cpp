// The operations a meeting session can ask Cernere's permit for (meetings-session.md §2.5).
#include "meetings/operation_policy.hpp"

#include <string_view>

#include "support/refusal.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::meetings;
using Risk = aedilis::cernere::ServiceOperationRisk;

std::string refusal(std::string_view method, std::string_view path) {
	return aedilis::testing::refusal_of([=] { return meeting_operation(method, path); });
}

}

AEDILIS_TEST(operations_on_no_meeting) {
	CHECK(meeting_operation("GET", "/") == (MeetingOperation{"meetings.list.read", Risk::SensitiveRead}));
	CHECK(meeting_operation("POST", "/") == (MeetingOperation{"meetings.create", Risk::Important}));
	CHECK(meeting_operation("GET", "/facilities") == (MeetingOperation{"meetings.facilities.read", Risk::Read}));
	CHECK(meeting_operation("GET", "/mine") == (MeetingOperation{"meetings.mine.read", Risk::SensitiveRead}));
	CHECK(meeting_operation("POST", "/session") == (MeetingOperation{"meetings.session.ensure", Risk::Important}));
	CHECK(meeting_operation("POST", "/session/link") == (MeetingOperation{"meetings.session.link", Risk::Important}));
	CHECK(meeting_operation("POST", "/session/notifications/retry")
		== (MeetingOperation{"meetings.notifications.retry", Risk::Important}));
}

AEDILIS_TEST(operations_on_one_meeting) {
	CHECK(meeting_operation("GET", "/one")
		== (MeetingOperation{"meetings.read", Risk::SensitiveRead, "one", "", false}));
	CHECK(meeting_operation("PATCH", "/one") == (MeetingOperation{"meetings.update", Risk::Important, "one", "", true}));
	CHECK(meeting_operation("DELETE", "/one") == (MeetingOperation{"meetings.cancel", Risk::Important, "one", "", true}));
	CHECK(meeting_operation("POST", "/one/finalize")
		== (MeetingOperation{"meetings.finalize", Risk::Important, "one", "", true}));
	CHECK(meeting_operation("POST", "/one/responses")
		== (MeetingOperation{"meetings.response.create", Risk::Important, "one", "", false}));
	CHECK(meeting_operation("PATCH", "/one/responses/two")
		== (MeetingOperation{"meetings.response.update", Risk::Important, "one", "two", false}));
	CHECK(meeting_operation("DELETE", "/one/responses/two")
		== (MeetingOperation{"meetings.response.delete", Risk::Important, "one", "two", false}));
}

AEDILIS_TEST(other_requests_are_no_operation) {
	constexpr const char* kRefusal = "403 許可された操作ではありません";
	CHECK(refusal("POST", "/unknown/new-action") == kRefusal);
	CHECK(refusal("HEAD", "/one") == kRefusal);
	CHECK(refusal("GET", "/one/") == kRefusal);
	CHECK(refusal("GET", "/one/responses") == kRefusal);
	CHECK(refusal("PATCH", "/one/responses") == kRefusal);
	CHECK(refusal("POST", "/one/finalize/now") == kRefusal);
	CHECK(refusal("DELETE", "/one/responses/two/three") == kRefusal);
	CHECK(refusal("POST", "/one/glab-event/finalize") == kRefusal);
	CHECK(refusal("POST", "//") == kRefusal);
}
