#pragma once
// Signs the tokens of a gateway as Ostiarius does: base64url(JSON) "." base64url(signature).
#include <string>
#include <string_view>

#include "portus/crypto.hpp"
#include "portus/json.hpp"
#include "support/ed25519_key.hpp"

namespace aedilis::testing {

class GatewaySigner {
public:
	[[nodiscard]] std::string public_key_pem() const { return key_.public_pem(); }

	[[nodiscard]] std::string sign(const portus::Json& payload) const { return sign_text(payload.dump()); }

	// For payloads that are not JSON.
	[[nodiscard]] std::string sign_text(std::string_view payload) const {
		const std::string body = portus::base64url_encode(payload);
		return body + "." + portus::base64url_encode(key_.sign(body));
	}

private:
	Ed25519Key key_;
};

}
