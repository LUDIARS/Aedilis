#include "auth/authenticated_route.hpp"

#include <string>
#include <utility>

#include "auth/request_token.hpp"
#include "http/node_reply.hpp"

namespace aedilis::auth {

portus::Handler require_auth(std::shared_ptr<const TokenVerifier> verifier, AuthenticatedHandler next) {
	return [verifier = std::move(verifier), next = std::move(next)](portus::RequestContext& ctx) -> portus::Reply {
		const std::optional<std::string> token = request_token(ctx.headers);
		if (!token || token->empty()) return http::error_reply(401, "unauthorized");
		const std::optional<AuthIdentity> caller = verifier->verify(*token);
		if (!caller) return http::error_reply(401, "invalid_token");
		return next(ctx, *caller);
	};
}

AuthenticatedHandler require_admin(AuthenticatedHandler next) {
	return [next = std::move(next)](portus::RequestContext& ctx, const AuthIdentity& caller) -> portus::Reply {
		if (!caller.is_admin) return http::error_reply(403, "admin_required");
		return next(ctx, caller);
	};
}

std::optional<AuthIdentity> optional_identity(const portus::Headers& headers, const TokenVerifier& verifier) {
	try {
		const std::optional<std::string> token = request_token(headers);
		if (!token || token->empty()) return std::nullopt;
		return verifier.verify(*token);
	} catch (const MalformedTokenCookie&) {
		return std::nullopt;
	}
}

}
