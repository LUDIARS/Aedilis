#include "cernere/composite_delegation.hpp"

#include <algorithm>
#include <array>
#include <cstdint>

#include "cernere/authority_http.hpp"
#include "cernere/delegation_digest.hpp"
#include "http/request_target.hpp"
#include "portus/util.hpp"

namespace aedilis::cernere {

namespace {

constexpr std::int64_t kMaxLifetimeMs = 30000;

// A delegation answer must not hand out anything that could be used a second time.
constexpr std::array<std::string_view, 5> kReusableTokens = {
	"accessToken",
	"refreshToken",
	"projectToken",
	"serviceToken",
	"sessionToken",
};

portus::Json consume_body(std::string_view token, const DelegatedOperation& operation) {
	if (operation.action.empty() || operation.target.empty()) {
		throw CompositeError("A classified canonical delegated HTTP resource is required");
	}
	if (!http::is_canonical_request_target(operation.target)) {
		throw CompositeError("Invalid delegated request path");
	}
	return portus::Json::object({
		{"delegationToken", token},
		{"action", operation.action},
		{"method", operation.method},
		{"path", operation.target},
		{"resource", operation.target},
		{"requestId", operation.request_id},
		{"headersDigest", delegation_headers_digest(operation.headers, operation.additional_headers)},
		{"contentDigest", sha256_base64url(operation.body)},
	});
}

void require_no_reusable_token(const portus::Json& answer) {
	const bool has_token =
		std::ranges::any_of(kReusableTokens, [&answer](std::string_view key) { return answer.find(key) != nullptr; });
	if (!answer.is_object() || has_token) throw CompositeError("Invalid delegation authority response");
}

}

CompositeDelegations::CompositeDelegations(AuthorityCall call) : call_(std::move(call)) {}

DelegationDecision CompositeDelegations::consume(std::string_view token, const DelegatedOperation& operation,
	ServiceOperationRisk risk) const {
	if (!is_capability(token)) throw CompositeError("Invalid delegation capability");
	const portus::Json answer = call_("consume-delegation", consume_body(token, operation));
	require_no_reusable_token(answer);
	const std::int64_t now_ms = portus::now_ms();
	ServiceMetadata metadata = read_service_metadata(answer, now_ms);
	const std::string& source_project = answer.at("sourceProject").as_string();
	const bool matches = answer.at("allowed").as_bool() && answer.at("requestId").as_string() == operation.request_id
		&& !operation.request_id.empty() && metadata.project_key == kProjectKey && !source_project.empty()
		&& source_project != kProjectKey && is_risk(answer.at("risk"), risk);
	if (!matches) throw CompositeError("Delegation destination or risk does not match");
	if (is_after(metadata.expires_at, now_ms + kMaxLifetimeMs)) throw CompositeError("Invalid delegation lifetime");
	return {std::move(metadata.user), std::move(metadata.project_key), std::move(metadata.expires_at), source_project,
		std::string(operation.request_id), risk};
}

}
