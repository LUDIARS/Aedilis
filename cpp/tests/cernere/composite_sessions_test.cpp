// Service sessions and operations with a one-time permit (auth.md §4.4 E6, §9.5).
#include "cernere/composite_sessions.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "portus/util.hpp"
#include "support/fake_authority.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::cernere;
using aedilis::testing::FakeAuthority;
using portus::Json;

const std::string kSessionId(43, 's');

const ServiceOperation kUpdate{
	.action = "meetings.update",
	.resource = "/api/meetings/one",
	.body = R"({"revision":1})",
	.request_id = "request-one",
};

// Runs kUpdate (or another operation) and records the order of the steps.
class SessionUnderTest {
public:
	SessionUnderTest() : sessions(authority.function()), session(sessions.bind("project-token", kSessionId)) {}

	std::string run(const ServiceOperation& operation = kUpdate,
		ServiceOperationRisk risk = ServiceOperationRisk::Important, bool is_allowed = true) {
		return sessions.run(session, operation, risk,
			[this, is_allowed](const ServiceOperationDecision&) {
				steps.emplace_back("acl");
				return is_allowed;
			},
			[this] {
				steps.emplace_back("execute");
				return std::string("done");
			});
	}

	FakeAuthority authority;
	CompositeSessions sessions;
	BoundServiceSession session;
	std::vector<std::string> steps;
};

}

AEDILIS_TEST(session_is_bound_to_the_digest_of_its_id) {
	SessionUnderTest under_test;
	CHECK(under_test.session.session_binding == sha256_base64url(kSessionId));
	CHECK(under_test.session.user == (CernereUser{"cr-organizer", "Organizer", std::nullopt, "general"}));
	CHECK(under_test.session.project_key == "aedilis");
	CHECK(under_test.authority.calls().front().body.dump()
		== Json::object({{"projectToken", "project-token"},
			{"sessionBinding", sha256_base64url(kSessionId)}}).dump());
	CHECK_THROWS_MESSAGE(under_test.sessions.bind("project-token", "short"), CompositeError,
		"A random service session ID is required");
	CHECK_THROWS_MESSAGE(under_test.sessions.bind("", kSessionId), CompositeError,
		"A random service session ID is required");
}

AEDILIS_TEST(operation_runs_after_its_permit_and_the_current_permissions) {
	SessionUnderTest under_test;
	CHECK(under_test.run() == "done");
	CHECK(under_test.authority.actions() == std::vector<std::string>({"bind", "authorize", "consume"}));
	CHECK(under_test.steps == std::vector<std::string>({"acl", "execute"}));
	const Json& consumed = under_test.authority.calls().back().body;
	CHECK(consumed.at("action").as_string() == "meetings.update");
	CHECK(consumed.at("resource").as_string() == "/api/meetings/one");
	CHECK(consumed.at("sessionBinding").as_string() == under_test.session.session_binding);
	CHECK(consumed.at("requestId").as_string() == "request-one");
	CHECK(consumed.at("contentDigest").as_string() == "2FYLdljHkr3e1pg3sFXi7VRwi-YSO3u0zJ-t8mHqCR8");
	CHECK(consumed.at("permit").as_string() == std::string(43, 'p'));
}

AEDILIS_TEST(operation_without_a_request_id_gets_a_new_one) {
	SessionUnderTest under_test;
	ServiceOperation operation = kUpdate;
	operation.request_id = std::nullopt;
	CHECK(under_test.run(operation) == "done");
	CHECK(under_test.authority.calls().back().body.at("requestId").as_string().size() == 36);
}

AEDILIS_TEST(operation_with_another_risk_does_not_run) {
	SessionUnderTest under_test;
	under_test.authority.override_answer("authorize", [](Json& answer) { answer.set("risk", "read"); });
	CHECK_THROWS_MESSAGE(under_test.run(), CompositeError, "Invalid service operation permit or risk mismatch");
	CHECK(under_test.steps.empty());
}

AEDILIS_TEST(operation_that_is_not_allowed_does_not_run) {
	SessionUnderTest refused;
	refused.authority.override_answer("consume", [](Json& answer) { answer.set("allowed", false); });
	CHECK_THROWS_MESSAGE(refused.run(), CompositeError, "Service operation was not authorized");
	CHECK(refused.steps.empty());
	SessionUnderTest denied;
	CHECK_THROWS_MESSAGE(denied.run(kUpdate, ServiceOperationRisk::Important, false), CompositeError,
		"Service resource access denied");
	CHECK(denied.steps == std::vector<std::string>({"acl"}));
}

AEDILIS_TEST(operation_without_an_action_is_refused_before_any_call) {
	SessionUnderTest under_test;
	ServiceOperation operation = kUpdate;
	operation.action.clear();
	CHECK_THROWS_MESSAGE(under_test.run(operation), CompositeError,
		"Classified service action, resource and risk are required");
	CHECK(under_test.authority.actions() == std::vector<std::string>({"bind"}));
}

AEDILIS_TEST(session_check_refuses_a_changed_user) {
	SessionUnderTest under_test;
	CHECK(under_test.sessions.check(under_test.session).user == under_test.session.user);
	under_test.authority.override_answer("check", [](Json& answer) {
		Json user = answer.at("user");
		user.set("role", "admin");
		answer.set("user", user);
	});
	CHECK_THROWS_MESSAGE(under_test.sessions.check(under_test.session), CompositeError,
		"Service session identity changed");
}

AEDILIS_TEST(expired_session_is_refused_without_a_call) {
	SessionUnderTest under_test;
	under_test.session.expires_at = portus::iso_time(portus::now_ms() - 1);
	CHECK_THROWS_MESSAGE(under_test.sessions.check(under_test.session), CompositeError,
		"Service session expired; sign in again");
	CHECK_THROWS_MESSAGE(under_test.run(), CompositeError, "Service session expired; sign in again");
	CHECK(under_test.authority.actions() == std::vector<std::string>({"bind"}));
}

AEDILIS_TEST(session_revocation_must_be_confirmed) {
	SessionUnderTest under_test;
	under_test.sessions.revoke(under_test.session);
	under_test.authority.override_answer("revoke", [](Json& answer) { answer.set("revoked", false); });
	bool refused = false;
	try {
		under_test.sessions.revoke(under_test.session);
	} catch (const CompositeError& error) {
		refused = std::string_view(error.what()) == "Service session revocation was not confirmed";
	}
	CHECK(refused);
}
