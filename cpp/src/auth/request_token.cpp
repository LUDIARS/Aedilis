#include "auth/request_token.hpp"

#include <cstddef>
#include <string_view>

#include "http/header_text.hpp"
#include "portus/util.hpp"

namespace aedilis::auth {

namespace {

constexpr std::string_view kBearerScheme = "bearer ";
constexpr std::string_view kTokenCookie = "cernere_token=";

std::optional<std::string> bearer_token(const portus::Headers& headers) {
	const std::optional<std::string> value = http::header_value(headers, "authorization");
	if (!value || portus::to_lower(std::string_view(*value).substr(0, kBearerScheme.size())) != kBearerScheme) {
		return std::nullopt;
	}
	return std::string(http::trim_latin1(std::string_view(*value).substr(kBearerScheme.size())));
}

// The first match of /(?:^|;\s*)cernere_token=([^;]+)/. The view borrows cookie.
std::optional<std::string_view> token_cookie(std::string_view cookie) {
	std::string_view rest = cookie;
	for (;;) {
		const std::size_t end = rest.find(';');
		const std::string_view pair = rest.substr(0, end);
		if (pair.starts_with(kTokenCookie) && pair.size() > kTokenCookie.size()) return pair.substr(kTokenCookie.size());
		if (end == std::string_view::npos) return std::nullopt;
		rest.remove_prefix(end + 1);
		while (!rest.empty() && http::is_latin1_space(rest.front())) rest.remove_prefix(1);
	}
}

}

std::optional<std::string> request_token(const portus::Headers& headers) {
	if (std::optional<std::string> token = bearer_token(headers)) return token;
	const std::string cookie = http::cookie_header(headers);
	const std::optional<std::string_view> value = token_cookie(cookie);
	if (!value) return std::nullopt;
	std::string token;
	if (!portus::percent_decode_strict(http::utf8_from_latin1(*value), token)) throw MalformedTokenCookie();
	return token;
}

}
