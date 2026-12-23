#pragma once
// An Ed25519 key pair made for one test. The service itself only verifies.
#include <memory>
#include <string>
#include <string_view>

#include <openssl/evp.h>

namespace aedilis::testing {

struct FreeEvpKey {
	void operator()(EVP_PKEY* key) const noexcept { EVP_PKEY_free(key); }
};
using EvpKey = std::unique_ptr<EVP_PKEY, FreeEvpKey>;

class Ed25519Key {
public:
	Ed25519Key();

	// The raw 32 bytes.
	[[nodiscard]] std::string public_bytes() const;
	// SubjectPublicKeyInfo, as a gateway registers it.
	[[nodiscard]] std::string public_pem() const;
	// The raw 64 bytes.
	[[nodiscard]] std::string sign(std::string_view message) const;

private:
	EvpKey key_;
};

// The public key of a new RSA key pair as PEM: a key that no gateway may have.
[[nodiscard]] std::string new_rsa_public_pem();

}
