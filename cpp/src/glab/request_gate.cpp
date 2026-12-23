#include "glab/request_gate.hpp"

#include <array>
#include <cstddef>
#include <exception>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "booking_access/booking_context.hpp"
#include "cernere/authority_http.hpp"
#include "glab/delegated_call.hpp"
#include "glab/glab_replies.hpp"
#include "glab/operation_table.hpp"
#include "http/header_text.hpp"
#include "meetings/failure_name.hpp"
#include "portus/text.hpp"

namespace aedilis::glab {

namespace {

using cernere::DelegationDecision;

constexpr std::string_view kScheme = "Cernere-Delegation ";
constexpr std::string_view kSourceProject = "glab";
constexpr std::size_t kMaxRequestIdLength = 128;
constexpr std::array<std::string_view, 1> kGroupHeader = {booking_access::kBookingContextHeader};

// What GLab got from Cernere for one request.
struct DelegationProof {
	std::string token;
	std::string request_id;
};

std::optional<DelegationProof> read_proof(const GlabOperation& operation, const portus::Headers& headers) {
	const std::string authorization = http::header_value(headers, "authorization").value_or("");
	const std::string request_id = http::header_value(headers, "x-cernere-request-id").value_or("");
	if (!authorization.starts_with(kScheme)) return std::nullopt;
	std::string token = authorization.substr(kScheme.size());
	if (!cernere::is_capability(token)) return std::nullopt;
	// A comma also stands for a header that was sent twice.
	if (request_id.empty() || request_id.size() > kMaxRequestIdLength || request_id.contains(',')) return std::nullopt;
	if (!http::cookie_header(headers).empty()) return std::nullopt;
	if (operation.groups == GroupStatement::Required
		&& !http::header_value(headers, booking_access::kBookingContextHeader)) {
		return std::nullopt;
	}
	return DelegationProof{std::move(token), http::utf8_from_latin1(request_id)};
}

// The proof in a request for the operation, or the refusal. operation may be null.
std::expected<DelegationProof, portus::Reply> require_proof(const GlabOperation* operation,
	const portus::RequestContext& ctx) {
	if (!operation || !operation->matches(ctx.method, ctx.path)) return std::unexpected(unclassified_reply());
	std::optional<DelegationProof> proof = read_proof(*operation, ctx.headers);
	if (!proof) return std::unexpected(refusal_reply(401, "scoped_delegation_required"));
	return std::move(*proof);
}

DelegationDecision confirm(const GlabServices& services, const GlabOperation& operation, const DelegationProof& proof,
	const portus::RequestContext& ctx) {
	const bool has_groups = operation.groups != GroupStatement::Unused;
	const cernere::DelegatedOperation asked{
		.action = operation.action,
		.method = ctx.method,
		.target = ctx.target,
		.request_id = proof.request_id,
		.headers = ctx.headers,
		.additional_headers = has_groups ? std::span<const std::string_view>(kGroupHeader)
			: std::span<const std::string_view>(),
		.body = ctx.body,
	};
	const auto is_acceptable = [&ctx](const DelegationDecision& decision) {
		return !ctx.client_disconnected() && decision.source_project == kSourceProject
			&& !portus::ecma_trim(decision.user.id).empty();
	};
	return services.delegations.run(proof.token, asked, operation.risk, is_acceptable,
		[](const DelegationDecision& decision) { return decision; });
}

auth::AuthIdentity identity_of(const cernere::CernereUser& user, const auth::UserIds& admin_ids) {
	return {
		.user_id = user.id,
		.role = user.role,
		.display_name = user.display_name,
		.project_key = std::string(cernere::kProjectKey),
		.is_admin = admin_ids.contains(user.id),
	};
}

}

http::Admission glab_admission() {
	return [](portus::RequestContext& ctx) -> std::optional<portus::Reply> {
		if (!ctx.route || !ctx.route->path.starts_with(kGlabPath)) return std::nullopt;
		std::expected<DelegationProof, portus::Reply> proof =
			require_proof(find_operation(ctx.method, ctx.path), ctx);
		if (proof) return std::nullopt;
		return std::move(proof.error());
	};
}

portus::Reply answer_glab_request(const GlabServices& services, const GlabOperation& operation,
	portus::RequestContext& ctx) {
	std::expected<DelegationProof, portus::Reply> proof = require_proof(&operation, ctx);
	if (!proof) return std::move(proof.error());
	std::optional<DelegationDecision> decision;
	try {
		decision = confirm(services, operation, *proof, ctx);
	} catch (const std::exception& error) {
		services.log.warn("[glab] delegation not confirmed " + std::string(meetings::failure_name(error)));
		return refusal_reply(503, "current_delegation_unconfirmed");
	}
	const DelegatedCall call{ctx, identity_of(decision->user, services.admin_ids),
		portus::parse_iso8601_ms(decision->expires_at).value_or(0)};
	try {
		call.assert_active();
		return operation.execute(services, operation, call);
	} catch (const DelegationEnded&) {
		return ended_reply(408);
	}
}

}
