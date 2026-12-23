#pragma once
// Verification of Cernere's PASETO v4.public user tokens (verifyToken, auth.md §5.1). The signature, the PASETO
// encoding and the registered claims are Portus'; what the claims mean to Aedilis is here.
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "auth/auth_identity.hpp"
#include "portus/json.hpp"
#include "portus/paseto.hpp"
#include "portus/util.hpp"

namespace aedilis::auth {

// The identity in the claims of a verified token, or nullopt unless kind is "user_for_project" and sub is a
// non-empty string. A missing role is "general"; displayName and projectKey are kept only when they are strings.
[[nodiscard]] std::optional<AuthIdentity> identity_from_claims(const portus::Json& claims, const UserIds& admin_ids);

// Thread-safety: thread-safe. The key ring may be filled while tokens are verified; an empty ring accepts no token.
class TokenVerifier {
public:
	// keys must not be null. audience is AEDILIS_PUBLIC_URL after trimming; the aud claim must equal it exactly.
	TokenVerifier(std::shared_ptr<const portus::PasetoKeyRing> keys, std::string audience, UserIds admin_ids);

	// nullopt for every token that does not verify with any key, whatever the reason.
	[[nodiscard]] std::optional<AuthIdentity> verify(std::string_view token,
		std::int64_t now_ms = portus::now_ms()) const;

private:
	std::shared_ptr<const portus::PasetoKeyRing> keys_;
	std::string audience_;
	UserIds admin_ids_;
};

}
