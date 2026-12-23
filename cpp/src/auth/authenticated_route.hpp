#pragma once
// Routes that need a signed-in caller (requireAuth, requireAdmin; auth.md §2.3.2, §2.3.4).
#include <expected>
#include <functional>
#include <memory>
#include <optional>

#include "auth/auth_identity.hpp"
#include "auth/token_verifier.hpp"
#include "portus/http.hpp"

namespace aedilis::auth {

// A handler that gets the caller as an argument, so it cannot run without one (Node's getIdentity throws when the
// middleware is missing). The GLab routes call the same handlers with the identity of a delegation.
using AuthenticatedHandler = std::function<portus::Reply(portus::RequestContext& ctx, const AuthIdentity& caller)>;

// The caller, or the reply for a request without one: 401 {"error":"unauthorized"} without a token and 401
// {"error":"invalid_token"} when it does not verify. Needs only the headers and does not block.
// Throws MalformedTokenCookie (500, as in Node) for a malformed cernere_token cookie.
[[nodiscard]] std::expected<AuthIdentity, portus::Reply> authenticate(const portus::Headers& headers,
	const TokenVerifier& verifier);

// The reply of authenticate, or next(ctx, caller). verifier must not be null.
[[nodiscard]] portus::Handler require_auth(std::shared_ptr<const TokenVerifier> verifier, AuthenticatedHandler next);

// 403 {"error":"admin_required"} unless the caller is in AEDILIS_ADMIN_IDS. Compose inside require_auth.
[[nodiscard]] AuthenticatedHandler require_admin(AuthenticatedHandler next);

// The caller of an endpoint that also serves anonymous visitors. No token, a token that does not verify and a
// malformed cookie all give nullopt.
[[nodiscard]] std::optional<AuthIdentity> optional_identity(const portus::Headers& headers,
	const TokenVerifier& verifier);

}
