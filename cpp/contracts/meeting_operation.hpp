#pragma once
// C-6 predicate (the C++ twin of server/contracts/meeting-operation.contract.ts). The order of the permit, the
// checks and the operation is tested in tests/meetings/meeting_sessions_test.cpp.
#include <cstddef>
#include <string_view>

#include "augur/contract_runtime.hpp"
#include "cernere/composite_metadata.hpp"
#include "cernere/composite_sessions.hpp"

namespace aedilis::contracts {

// Only a classified operation of a real session gets this far.
inline bool meeting_operation_post(std::string_view session_id, const cernere::ServiceOperation& operation,
	cernere::ServiceOperationRisk risk) {
	constexpr std::size_t kMinSessionIdLength = 32;
	return session_id.size() >= kMinSessionIdLength && !operation.action.empty() && !operation.resource.empty()
		&& !cernere::to_text(risk).empty();
}

inline const auto meeting_operation = augur::post_only(
	[](std::string_view session_id, const cernere::ServiceOperation& operation, cernere::ServiceOperationRisk risk,
		const auto&, const auto&) { return meeting_operation_post(session_id, operation, risk); });

}
