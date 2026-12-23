#include "cernere/composite_sessions.hpp"

#include <cstddef>

#include "portus/id.hpp"
#include "portus/util.hpp"

namespace aedilis::cernere {

namespace {

constexpr std::size_t kMinSessionIdLength = 32;
constexpr std::size_t kMaxSessionIdLength = 512;
constexpr double kPermitLifetimeSeconds = 30;

// {"projectToken","sessionBinding"} of a session that has not expired by this clock.
portus::Json session_proof(const BoundServiceSession& session) {
	if (!is_after(session.expires_at, portus::now_ms())) {
		throw CompositeError("Service session expired; sign in again");
	}
	return portus::Json::object(
		{{"projectToken", session.project_token}, {"sessionBinding", session.session_binding}});
}

// The permit in the answer to "authorize".
std::string read_permit(const portus::Json& answer, ServiceOperationRisk risk) {
	const portus::Json& permit = answer.at("permit");
	const portus::Json& expires_in = answer.at("expiresIn");
	if (!is_capability(permit.as_string()) || expires_in.as_number() != kPermitLifetimeSeconds
		|| !is_risk(answer.at("risk"), risk)) {
		throw CompositeError("Invalid service operation permit or risk mismatch");
	}
	return permit.as_string();
}

}

CompositeSessions::CompositeSessions(AuthorityCall call) : call_(std::move(call)) {}

BoundServiceSession CompositeSessions::bind(const std::string& project_token, std::string_view session_id) const {
	if (project_token.empty() || session_id.size() < kMinSessionIdLength || session_id.size() > kMaxSessionIdLength) {
		throw CompositeError("A random service session ID is required");
	}
	std::string binding = sha256_base64url(session_id);
	const portus::Json answer = call_("bind",
		portus::Json::object({{"projectToken", project_token}, {"sessionBinding", binding}}));
	ServiceMetadata metadata = read_service_metadata(answer, portus::now_ms());
	return {project_token, std::move(binding), std::move(metadata.user), std::move(metadata.project_key),
		std::move(metadata.expires_at)};
}

BoundServiceSession CompositeSessions::check(const BoundServiceSession& session) const {
	const portus::Json answer = call_("check", session_proof(session));
	ServiceMetadata metadata = read_service_metadata(answer, portus::now_ms());
	if (metadata.user.id != session.user.id || metadata.project_key != session.project_key
		|| metadata.user.role != session.user.role) {
		throw CompositeError("Service session identity changed");
	}
	return {session.project_token, session.session_binding, std::move(metadata.user),
		std::move(metadata.project_key), std::move(metadata.expires_at)};
}

void CompositeSessions::revoke(const BoundServiceSession& session) const {
	const portus::Json answer = call_("revoke", session_proof(session));
	if (!answer.at("revoked").as_bool()) throw CompositeError("Service session revocation was not confirmed");
}

ServiceOperationDecision CompositeSessions::consume_permit(const BoundServiceSession& session,
	const ServiceOperation& operation, ServiceOperationRisk risk) const {
	if (operation.action.empty() || operation.resource.empty()) {
		throw CompositeError("Classified service action, resource and risk are required");
	}
	portus::Json body = session_proof(session);
	const std::string request_id = operation.request_id ? *operation.request_id : portus::uuidv4();
	body.set("action", operation.action);
	body.set("resource", operation.resource);
	body.set("requestId", request_id);
	body.set("contentDigest", sha256_base64url(operation.body));
	std::string permit = read_permit(call_("authorize", body), risk);
	body.set("permit", std::move(permit));
	const portus::Json consumed = call_("consume", body);
	if (!consumed.at("allowed").as_bool() || consumed.at("requestId") != portus::Json(request_id)
		|| !is_risk(consumed.at("risk"), risk)) {
		throw CompositeError("Service operation was not authorized");
	}
	return {risk, request_id};
}

}
