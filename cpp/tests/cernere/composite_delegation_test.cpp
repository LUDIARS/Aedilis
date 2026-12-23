// Operations that GLab delegates, confirmed by Cernere (auth.md §4.5, §7.8).
#include "cernere/composite_delegation.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "cernere/delegation_digest.hpp"
#include "portus/util.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::cernere;
using portus::Json;

const std::string kToken(43, 'd');
constexpr std::int64_t kLifetimeMs = 20'000;

// What Cernere answers to a valid token.
Json consumed() {
	return Json::object({
		{"allowed", true},
		{"requestId", "request-one"},
		{"risk", "important"},
		{"sourceProject", "glab"},
		{"projectKey", "aedilis"},
		{"user", Json::object({{"id", "one"}, {"role", "general"}, {"displayName", "One"}, {"email", Json()}})},
		{"expiresAt", portus::iso_time(portus::now_ms() + kLifetimeMs)},
	});
}

Json changed(std::string_view name, Json value) {
	Json answer = consumed();
	answer.set(std::string(name), std::move(value));
	return answer;
}

class DelegationUnderTest {
public:
	explicit DelegationUnderTest(Json answer = consumed())
		: delegations_([this, answer = std::move(answer)](std::string_view action, const Json& body) {
			  called = std::string(action);
			  sent = body;
			  return answer;
		  }) {}

	std::string run(std::string_view target = "/api/glab/reservations?x=1", std::string_view token = kToken,
		bool is_allowed = true) {
		const DelegatedOperation operation{
			.action = "reservations.create",
			.method = "POST",
			.target = target,
			.request_id = "request-one",
			.headers = headers_,
			.additional_headers = {},
			.body = "{}",
		};
		return delegations_.run(token, operation, ServiceOperationRisk::Important,
			[is_allowed](const DelegationDecision&) { return is_allowed; },
			[this](const DelegationDecision& decision) {
				++executions;
				return decision.source_project + ":" + decision.user.id;
			});
	}

	std::string called;
	Json sent;
	int executions = 0;

private:
	const portus::Headers headers_;
	const CompositeDelegations delegations_;
};

}

AEDILIS_TEST(delegated_operation_is_confirmed_before_it_runs) {
	DelegationUnderTest under_test;
	CHECK(under_test.run() == "glab:one");
	CHECK(under_test.called == "consume-delegation");
	const Json& sent = under_test.sent;
	CHECK(sent.at("delegationToken").as_string() == kToken);
	CHECK(sent.at("action").as_string() == "reservations.create");
	CHECK(sent.at("method").as_string() == "POST");
	CHECK(sent.at("path").as_string() == "/api/glab/reservations?x=1");
	CHECK(sent.at("resource") == sent.at("path"));
	CHECK(sent.at("requestId").as_string() == "request-one");
	CHECK(sent.at("headersDigest").as_string() == delegation_headers_digest(portus::Headers(), {}));
	CHECK(sent.at("contentDigest").as_string() == sha256_base64url("{}"));
}

AEDILIS_TEST(delegation_with_an_unusable_request_is_refused_without_a_call) {
	DelegationUnderTest under_test;
	CHECK_THROWS_MESSAGE(under_test.run("/api/x/../y"), CompositeError, "Invalid delegated request path");
	CHECK_THROWS_MESSAGE(under_test.run(""), CompositeError,
		"A classified canonical delegated HTTP resource is required");
	CHECK_THROWS_MESSAGE(under_test.run("/api/y", "short"), CompositeError, "Invalid delegation capability");
	CHECK(under_test.called.empty());
}

AEDILIS_TEST(delegation_answer_for_something_else_is_refused) {
	const auto refuses = [](Json answer, std::string_view message) {
		DelegationUnderTest under_test(std::move(answer));
		CHECK_THROWS_MESSAGE(under_test.run(), CompositeError, message);
		CHECK(under_test.executions == 0);
	};
	constexpr std::string_view kMismatch = "Delegation destination or risk does not match";
	refuses(changed("allowed", false), kMismatch);
	refuses(changed("requestId", "request-two"), kMismatch);
	refuses(changed("risk", "read"), kMismatch);
	refuses(changed("sourceProject", "aedilis"), kMismatch);
	refuses(changed("sourceProject", Json()), kMismatch);
	refuses(changed("projectKey", "actio"), kMismatch);
	refuses(changed("expiresAt", portus::iso_time(portus::now_ms() + 60'000)), "Invalid delegation lifetime");
	refuses(changed("expiresAt", portus::iso_time(portus::now_ms() - 1)), "Invalid service authority response");
	refuses(changed("user", Json()), "Invalid service authority response");
	refuses(changed("sessionToken", Json()), "Invalid delegation authority response");
	refuses(Json(), "Invalid delegation authority response");
}

AEDILIS_TEST(delegated_operation_needs_the_current_permission) {
	DelegationUnderTest under_test;
	CHECK_THROWS_MESSAGE(under_test.run("/api/y", kToken, false), CompositeError,
		"Destination resource access denied");
	CHECK(under_test.executions == 0);
}

// The expected digests are SHA-256 over the JSON that delegationHeadersDigest builds, computed outside this code.
AEDILIS_TEST(delegation_digest_covers_the_semantic_headers) {
	CHECK(delegation_headers_digest(portus::Headers(), {}) == "eOSFM1-jPtEN3jb4xTSGniq8-vMyZjGJHIyXmTokgk8");
	portus::Headers headers;
	headers.add("Accept", "a");
	headers.add("Accept", "b");
	headers.add("Content-Type", "application/json");
	headers.add("Idempotency-Key", "");
	headers.add("X-Route", "caf\xE9");	// Latin-1, as Node reads header bytes
	headers.add("X-Other", "not covered");
	constexpr std::array<std::string_view, 1> kAdditional = {"x-route"};
	CHECK(delegation_headers_digest(headers, kAdditional) == "WVhdwesdfKhF7H2z-2AfAjEmCDrCyGfB8_AzLtqn75w");
}

AEDILIS_TEST(delegation_digest_never_covers_credentials) {
	for (const std::string_view name : {"authorization", "proxy-authorization", "cookie", "set-cookie",
			 "x-cernere-delegation"}) {
		const std::array<std::string_view, 1> additional = {name};
		CHECK_THROWS_MESSAGE(delegation_headers_digest(portus::Headers(), additional), CompositeError,
			"Authentication headers cannot be semantic delegation headers");
	}
	const std::vector<std::string_view> many(33, "x-route");
	CHECK_THROWS_MESSAGE(delegation_headers_digest(portus::Headers(), many), CompositeError,
		"Too many delegated semantic headers");
}
