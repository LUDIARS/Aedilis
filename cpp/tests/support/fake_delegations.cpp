#include "support/fake_delegations.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

#include "booking_access/booking_context.hpp"
#include "cernere/composite_error.hpp"
#include "cernere/delegation_digest.hpp"
#include "portus/util.hpp"
#include "support/test.hpp"

namespace aedilis::testing {

namespace {

using portus::Json;

// What everybody may read.
bool is_public(std::string_view action) {
	return action.starts_with("facility.") || action == "reservation.capabilities";
}

std::string_view risk_of(std::string_view action) {
	if (is_public(action)) return "read";
	const bool is_reading =
		action.ends_with(".read") || action == "reservations.list" || action == "reservations.own";
	return is_reading ? "sensitive_read" : "important";
}

std::string headers_digest(const ApiCall& call, std::string_view action) {
	static constexpr std::array<std::string_view, 1> kGroups = {booking_access::kBookingContextHeader};
	portus::Headers headers;
	for (const auto& [name, value] : call.headers) headers.add(name, value);
	return cernere::delegation_headers_digest(headers,
		is_public(action) ? std::span<const std::string_view>() : std::span<const std::string_view>(kGroups));
}

}

cernere::AuthorityCall FakeDelegations::function() {
	return [this](std::string_view action, const Json& request) {
		++asked;
		CHECK(action == "consume-delegation");
		if (before_answer) before_answer();
		return confirm(request);
	};
}

ApiCall FakeDelegations::approve(ApiCall call, std::string_view base, const std::string& action,
	const std::string& user_id) {
	constexpr std::size_t kTokenLength = 43;
	const std::string number = std::to_string(approvals_.size() + 1);
	const std::string token = std::string(kTokenLength - number.size(), 'd') + number;
	const std::string request_id = "request-" + number;
	const std::string target = std::string(base) + call.path;
	approvals_[token] = {Json::object({
		{"delegationToken", token},
		{"action", action},
		{"method", call.method},
		{"path", target},
		{"resource", target},
		{"requestId", request_id},
		{"headersDigest", headers_digest(call, action)},
		{"contentDigest", cernere::sha256_base64url(call.method == "GET" ? std::string() : call.body)},
	}), user_id};
	call.headers.emplace_back("authorization", "Cernere-Delegation " + token);
	call.headers.emplace_back("x-cernere-request-id", request_id);
	return call;
}

Json FakeDelegations::confirm(const Json& request) {
	constexpr std::int64_t kLifetimeMs = 20'000;
	const auto found = approvals_.find(request.at("delegationToken").as_string());
	if (found == approvals_.end() || found->second.is_used) throw cernere::CompositeError("unknown approval");
	Approval& approval = found->second;
	const bool is_same = std::ranges::all_of(approval.request.members(),
		[&request](const auto& member) { return request.at(member.first) == member.second; });
	if (!is_same) throw cernere::CompositeError("another request");
	approval.is_used = true;
	return Json::object({
		{"allowed", true},
		{"requestId", request.at("requestId")},
		{"risk", risk_of(request.at("action").as_string())},
		{"sourceProject", source_project},
		{"projectKey", "aedilis"},
		{"user", Json::object({{"id", approval.user_id}, {"role", "general"}, {"displayName", "Somebody"},
			{"email", Json()}})},
		{"expiresAt", portus::iso_time(portus::now_ms() + kLifetimeMs)},
	});
}

}
