#pragma once
// The receiving side of a delegation: GLab asks Aedilis to do one operation for a user, and Cernere confirms it
// online (CompositeDelegations.run, auth.md §4.5).
// Port of @ludiars/cernere-composite delegation.ts, see composite_error.hpp.
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "cernere/composite_error.hpp"
#include "cernere/composite_metadata.hpp"
#include "portus/http_message.hpp"

namespace aedilis::cernere {

// The request as received. Everything is borrowed for the duration of the call.
struct DelegatedOperation {
	std::string_view action;
	std::string_view method;
	std::string_view target;		// path and query; also the delegated resource
	std::string_view request_id;
	const portus::Headers& headers;
	std::span<const std::string_view> additional_headers;	// see delegation_headers_digest
	std::string_view body;
};

struct DelegationDecision {
	CernereUser user;
	std::string project_key;
	std::string expires_at;
	std::string source_project;
	std::string request_id;
	ServiceOperationRisk risk = ServiceOperationRisk::Important;
};

// Thread-safety: as safe as the AuthorityCall.
class CompositeDelegations {
public:
	using Authorize = std::function<bool(const DelegationDecision&)>;

	explicit CompositeDelegations(AuthorityCall call);

	// Consume the one-time token for exactly this operation, ask authorize, then return execute(decision). execute
	// runs at most once. Throws CompositeError when any step refuses, and what authorize and execute throw.
	template<class Execute>
	auto run(std::string_view token, const DelegatedOperation& operation, ServiceOperationRisk risk,
		const Authorize& authorize, Execute&& execute) const {
		if (!authorize) throw CompositeError("Current destination resource authorization is required");
		const DelegationDecision decision = consume(token, operation, risk);
		if (!authorize(decision)) throw CompositeError("Destination resource access denied");
		return std::forward<Execute>(execute)(decision);
	}

private:
	[[nodiscard]] DelegationDecision consume(std::string_view token, const DelegatedOperation& operation,
		ServiceOperationRisk risk) const;

	AuthorityCall call_;
};

}
