#pragma once
// Service sessions bound to a Cernere user, and operations guarded by a one-time permit (auth.md §4.4 E6).
// Port of @ludiars/cernere-composite service-session.ts, see composite_error.hpp.
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "cernere/composite_error.hpp"
#include "cernere/composite_metadata.hpp"

namespace aedilis::cernere {

struct BoundServiceSession {
	std::string project_token;		// secret: never log or return it
	std::string session_binding;	// base64url(SHA-256(session ID))
	CernereUser user;
	std::string project_key;
	std::string expires_at;			// ISO 8601
};

struct ServiceOperation {
	std::string action;
	std::string resource;
	std::string body;						// the exact request bytes; empty for a GET
	std::optional<std::string> request_id;	// a new UUID when absent
};

struct ServiceOperationDecision {
	ServiceOperationRisk risk = ServiceOperationRisk::Important;
	std::string request_id;
};

// Nothing is cached and nothing is retried: every check asks Cernere.
// Thread-safety: as safe as the AuthorityCall.
class CompositeSessions {
public:
	// Looks at the current permissions on the target data; false refuses the operation.
	using Authorize = std::function<bool(const ServiceOperationDecision&)>;

	explicit CompositeSessions(AuthorityCall call);

	// Bind a new random session ID (32 to 512 characters) to the user of project_token.
	[[nodiscard]] BoundServiceSession bind(const std::string& project_token, std::string_view session_id) const;
	// Ask whether the session is still valid for the same user, project and role.
	[[nodiscard]] BoundServiceSession check(const BoundServiceSession& session) const;
	void revoke(const BoundServiceSession& session) const;

	// Obtain and consume a permit for the operation, ask authorize, then return execute(). No request to Cernere
	// follows authorize, so the caller may put authorize and execute into one database transaction. execute runs
	// at most once. Throws CompositeError when any step refuses, and what authorize and execute throw.
	template<class Execute>
	auto run(const BoundServiceSession& session, const ServiceOperation& operation, ServiceOperationRisk risk,
		const Authorize& authorize, Execute&& execute) const {
		if (!authorize) throw CompositeError("Current resource authorization is required");
		const ServiceOperationDecision decision = consume_permit(session, operation, risk);
		if (!authorize(decision)) throw CompositeError("Service resource access denied");
		return std::forward<Execute>(execute)();
	}

private:
	[[nodiscard]] ServiceOperationDecision consume_permit(const BoundServiceSession& session,
		const ServiceOperation& operation, ServiceOperationRisk risk) const;

	AuthorityCall call_;
};

}
