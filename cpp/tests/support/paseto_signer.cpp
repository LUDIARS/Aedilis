#include "support/paseto_signer.hpp"

#include <cstdint>
#include <initializer_list>

#include "portus/crypto.hpp"

namespace aedilis::testing {

namespace {

constexpr std::string_view kHeader = "v4.public.";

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

}

std::string PasetoSigner::sign_text(std::string_view payload, std::string_view footer) const {
	std::string signed_payload(payload);
	signed_payload += key_.sign(pre_authentication_encoding({kHeader, payload, footer, {}}));
	std::string token(kHeader);
	token += portus::base64url_encode(signed_payload);
	if (!footer.empty()) token += "." + portus::base64url_encode(footer);
	return token;
}

}
