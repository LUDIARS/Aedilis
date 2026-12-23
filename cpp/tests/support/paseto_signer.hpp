#pragma once
// Issues PASETO v4.public tokens with a key made for the test, as Cernere does. The service itself only verifies.
#include <memory>
#include <string>
#include <string_view>

#include <openssl/evp.h>

#include "portus/json.hpp"

namespace aedilis::testing {

class PasetoSigner {
public:
	PasetoSigner();

	// The raw 32 bytes.
	[[nodiscard]] std::string public_key() const;
	[[nodiscard]] std::string sign_text(std::string_view payload, std::string_view footer = {}) const;
	[[nodiscard]] std::string sign(const portus::Json& claims) const { return sign_text(claims.dump()); }

private:
	struct FreeKey {
		void operator()(EVP_PKEY* key) const noexcept { EVP_PKEY_free(key); }
	};
	std::unique_ptr<EVP_PKEY, FreeKey> key_;
};

}
