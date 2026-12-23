#include "checkin/gateway_token.hpp"

#include <cstddef>

#include "portus/crypto.hpp"

namespace aedilis::checkin {

namespace {

constexpr std::size_t kTokenBytes = 32;
constexpr std::size_t kMinTokenLength = 32;
constexpr std::string_view kScheme = "Bearer ";
constexpr std::string_view kBase64UrlCharacters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

}

std::string issue_gateway_token() {
	return portus::base64url_encode(portus::random_bytes(kTokenBytes));
}

std::string hash_gateway_token(std::string_view token) {
	return portus::hex(portus::sha256(token));
}

std::optional<std::string_view> gateway_token_from(std::string_view authorization) noexcept {
	if (!authorization.starts_with(kScheme)) return std::nullopt;
	const std::string_view token = authorization.substr(kScheme.size());
	if (token.size() < kMinTokenLength) return std::nullopt;
	if (token.find_first_not_of(kBase64UrlCharacters) != std::string_view::npos) return std::nullopt;
	return token;
}

}
