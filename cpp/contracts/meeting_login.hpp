#pragma once
// C-5 predicate (the C++ twin of server/contracts/meeting-login.contract.ts).
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "augur/contract_runtime.hpp"
#include "cernere/authority_http.hpp"
#include "cernere/composite_client.hpp"
#include "cernere/composite_metadata.hpp"
#include "meetings/meeting_sessions.hpp"
#include "portus/text.hpp"
#include "portus/util.hpp"

namespace aedilis::contracts {

// The session has an ID of our own that the grant is bound to, and it ends with the grant or before it.
inline bool meeting_login_post(const meetings::MeetingSession& session, std::string_view verifier,
	std::int64_t now_ms = portus::now_ms()) {
	const std::optional<std::int64_t> grant_expiry = portus::parse_iso8601_ms(session.grant.expires_at, {});
	return cernere::is_pkce_verifier(verifier) && cernere::is_capability(session.id)
		&& session.grant.project_key == cernere::kProjectKey && !session.grant.user.id.empty()
		&& session.grant.session_binding == cernere::sha256_base64url(session.id)
		&& grant_expiry && *grant_expiry >= session.expires_at && session.expires_at > now_ms
		&& session.expires_at <= now_ms + meetings::kMaxSessionMs;
}

inline const auto meeting_login = augur::post_only(
	[](const meetings::MeetingSession& session, const std::string&, const std::string&,
		const std::string& verifier) { return meeting_login_post(session, verifier); });

}
