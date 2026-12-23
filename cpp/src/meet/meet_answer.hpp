#pragma once
// Answering a request to managed Meet (the middleware and onError in routes.ts; meet.md §2.0).
#include "auth/auth_identity.hpp"
#include "meet/meet_operation.hpp"
#include "meet/meet_request.hpp"
#include "portus/http.hpp"

namespace aedilis::meet {

inline constexpr const char* kMeetFailure = "Meet連携に失敗しました。再読込してください";

// Run the checks and the handler, with every failure as a reply. Nothing about an unexpected failure reaches the
// caller; its kind is logged. No answer may be cached.
[[nodiscard]] portus::Reply answer_meet_request(const MeetServices& services, MeetHandler handler,
	const portus::RequestContext& ctx);

// answer_meet_request for a caller whom a delegation of GLab names instead of a token. The request goes on only as
// long as operation lets it.
[[nodiscard]] portus::Reply answer_delegated_meet_request(const MeetServices& services, MeetHandler handler,
	const portus::RequestContext& ctx, const auth::AuthIdentity& caller, const MeetOperation& operation);

}
