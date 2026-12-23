#include "support/paseto_signer.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <stdexcept>

#include "portus/crypto.hpp"

namespace aedilis::testing {

namespace {

constexpr std::string_view kHeader = "v4.public.";
constexpr std::size_t kKeyBytes = 32;
constexpr std::size_t kSignatureBytes = 64;

void require(bool condition) {
	if (!condition) throw std::runtime_error("the test could not sign a token");
}

const unsigned char* bytes_of(std::string_view text) {
	return reinterpret_cast<const unsigned char*>(text.data());
}

std::string little_endian_64(std::uint64_t value) {
	std::string out;
	for (int i = 0; i < 8; ++i) out.push_back(static_cast<char>((value >> (8 * i)) & 0xFFU));
	return out;
}

// PASETO's Pre-Authentication Encoding.
std::string pre_authentication_encoding(std::initializer_list<std::string_view> pieces) {
	std::string out = little_endian_64(pieces.size());
	for (const std::string_view piece : pieces) {
		out += little_endian_64(piece.size());
		out += piece;
	}
	return out;
}

struct FreeContext {
	void operator()(EVP_MD_CTX* context) const noexcept { EVP_MD_CTX_free(context); }
};

}

PasetoSigner::PasetoSigner() : key_(EVP_PKEY_Q_keygen(nullptr, nullptr, "ED25519")) {
	require(key_ != nullptr);
}

std::string PasetoSigner::public_key() const {
	std::array<unsigned char, kKeyBytes> raw{};
	std::size_t size = raw.size();
	require(EVP_PKEY_get_raw_public_key(key_.get(), raw.data(), &size) == 1 && size == kKeyBytes);
	return {reinterpret_cast<const char*>(raw.data()), raw.size()};
}

std::string PasetoSigner::sign_text(std::string_view payload, std::string_view footer) const {
	const std::string message = pre_authentication_encoding({kHeader, payload, footer, {}});
	const std::unique_ptr<EVP_MD_CTX, FreeContext> context(EVP_MD_CTX_new());
	require(context && EVP_DigestSignInit(context.get(), nullptr, nullptr, nullptr, key_.get()) == 1);
	std::array<unsigned char, kSignatureBytes> signature{};
	std::size_t size = signature.size();
	require(EVP_DigestSign(context.get(), signature.data(), &size, bytes_of(message), message.size()) == 1);
	require(size == kSignatureBytes);
	std::string signed_payload(payload);
	signed_payload.append(reinterpret_cast<const char*>(signature.data()), signature.size());
	std::string token(kHeader);
	token += portus::base64url_encode(signed_payload);
	if (!footer.empty()) token += "." + portus::base64url_encode(footer);
	return token;
}

}
