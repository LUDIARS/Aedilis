#include "support/ed25519_key.hpp"

#include <array>
#include <cstddef>
#include <stdexcept>

#include <openssl/bio.h>
#include <openssl/pem.h>

namespace aedilis::testing {

namespace {

constexpr std::size_t kKeyBytes = 32;
constexpr std::size_t kSignatureBytes = 64;
constexpr std::size_t kRsaBits = 2048;

void require(bool condition) {
	if (!condition) throw std::runtime_error("the test could not use its key");
}

struct FreeContext {
	void operator()(EVP_MD_CTX* context) const noexcept { EVP_MD_CTX_free(context); }
};

struct FreeBio {
	void operator()(BIO* bio) const noexcept { BIO_free(bio); }
};

std::string pem_of(EVP_PKEY* key) {
	const std::unique_ptr<BIO, FreeBio> memory(BIO_new(BIO_s_mem()));
	require(memory && PEM_write_bio_PUBKEY(memory.get(), key) == 1);
	std::string pem(BIO_ctrl_pending(memory.get()), '\0');
	require(BIO_read(memory.get(), pem.data(), static_cast<int>(pem.size())) == static_cast<int>(pem.size()));
	return pem;
}

}

Ed25519Key::Ed25519Key() : key_(EVP_PKEY_Q_keygen(nullptr, nullptr, "ED25519")) {
	require(key_ != nullptr);
}

std::string Ed25519Key::public_bytes() const {
	std::array<unsigned char, kKeyBytes> raw{};
	std::size_t size = raw.size();
	require(EVP_PKEY_get_raw_public_key(key_.get(), raw.data(), &size) == 1 && size == kKeyBytes);
	return {reinterpret_cast<const char*>(raw.data()), raw.size()};
}

std::string Ed25519Key::public_pem() const {
	return pem_of(key_.get());
}

std::string Ed25519Key::sign(std::string_view message) const {
	const std::unique_ptr<EVP_MD_CTX, FreeContext> context(EVP_MD_CTX_new());
	require(context && EVP_DigestSignInit(context.get(), nullptr, nullptr, nullptr, key_.get()) == 1);
	std::array<unsigned char, kSignatureBytes> signature{};
	std::size_t size = signature.size();
	require(EVP_DigestSign(context.get(), signature.data(), &size,
		reinterpret_cast<const unsigned char*>(message.data()), message.size()) == 1);
	require(size == kSignatureBytes);
	return {reinterpret_cast<const char*>(signature.data()), signature.size()};
}

std::string new_rsa_public_pem() {
	const EvpKey key(EVP_PKEY_Q_keygen(nullptr, nullptr, "RSA", kRsaBits));
	require(key != nullptr);
	return pem_of(key.get());
}

}
