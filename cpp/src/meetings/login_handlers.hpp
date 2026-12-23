#pragma once
// Signing in to the meeting pages through Cernere (cernere-login.ts; meetings-session.md §2.3). All are
// MeetingHandler.
#include "meetings/meeting_request.hpp"
#include "portus/http.hpp"

namespace aedilis::meetings {

// POST /session/login/start: {nonce}, which the browser also gets as a cookie.
[[nodiscard]] portus::Reply post_login_start(const MeetingServices& services, MeetingRequest& request);
// POST /session/login/complete: {nonce, code, verifier} from the same browser becomes a meeting session.
[[nodiscard]] portus::Reply post_login_completion(const MeetingServices& services, MeetingRequest& request);
// POST /session/logout: the cookies go away even when Cernere cannot be told.
[[nodiscard]] portus::Reply post_logout(const MeetingServices& services, MeetingRequest& request);

}
