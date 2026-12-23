#pragma once
// Issues PASETO v4.public tokens with a key made for the test, as Cernere does.
#include <string>
#include <string_view>

#include "portus/json.hpp"
#include "support/ed25519_key.hpp"

namespace aedilis::testing {

class PasetoSigner {
public:
	// The raw 32 bytes.
	[[nodiscard]] std::string public_key() const { return key_.public_bytes(); }
	[[nodiscard]] std::string sign_text(std::string_view payload, std::string_view footer = {}) const;
	[[nodiscard]] std::string sign(const portus::Json& claims) const { return sign_text(claims.dump()); }

private:
	Ed25519Key key_;
};

}
