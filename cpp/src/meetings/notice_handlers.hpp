#pragma once
// The Discord notices of the signed-in user (routes.ts; meetings-session.md §2.3). MeetingHandler and
// MeetingPreparation.
#include <optional>
#include <string>

#include "meetings/meeting_request.hpp"
#include "portus/http.hpp"

namespace aedilis::meetings {

// Make sure that the caller has linked a Discord account, when the request turns notices on.
void prepare_notice_setting(const MeetingServices& services, const portus::RequestContext& ctx,
	const std::optional<std::string>& user_id);
// POST /session/notifications: {enabled}
[[nodiscard]] portus::Reply post_notice_setting(const MeetingServices& services, MeetingRequest& request);

// GET /session/notifications: the latest notices and what became of them.
[[nodiscard]] portus::Reply get_notices(const MeetingServices& services, MeetingRequest& request);

// Make sure that the caller has linked a Discord account.
void prepare_notice_retry(const MeetingServices& services, const portus::RequestContext& ctx,
	const std::optional<std::string>& user_id);
// POST /session/notifications/retry: send the failed ones again.
[[nodiscard]] portus::Reply post_notice_retry(const MeetingServices& services, MeetingRequest& request);

}
