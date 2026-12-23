// Where a request's token comes from (auth.md §2.3.1, §7.1).
#include "auth/request_token.hpp"

#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "support/test.hpp"

namespace {

using aedilis::auth::request_token;

portus::Headers headers_of(std::initializer_list<std::pair<std::string_view, std::string_view>> items) {
	portus::Headers headers;
	for (const auto& [name, value] : items) headers.add(name, value);
	return headers;
}

std::optional<std::string> from_authorization(std::string_view value) {
	return request_token(headers_of({{"Authorization", value}}));
}

std::optional<std::string> from_cookie(std::string_view value) {
	return request_token(headers_of({{"Cookie", value}}));
}

}

AEDILIS_TEST(token_comes_from_the_bearer_header) {
	CHECK(from_authorization("Bearer abc") == "abc");
	CHECK(from_authorization("bearer  abc") == "abc");
	CHECK(from_authorization("BEARER abc") == "abc");
	CHECK(!from_authorization("Bearer"));
	CHECK(!from_authorization("Bearerabc"));
	CHECK(!from_authorization("Basic x"));
	CHECK(!request_token(portus::Headers()));
}

AEDILIS_TEST(token_comes_from_the_cookie_without_a_bearer_header) {
	CHECK(request_token(headers_of({{"Authorization", "Basic x"}, {"Cookie", "cernere_token=abc"}})) == "abc");
	CHECK(request_token(headers_of({{"Authorization", "Bearer abc"}, {"Cookie", "cernere_token=other"}})) == "abc");
	CHECK(from_cookie("a=1; cernere_token=v4.public.x") == "v4.public.x");
	CHECK(from_cookie("a=1;cernere_token=x; b=2") == "x");
	CHECK(from_cookie("cernere_token=a%2Bb+c") == "a+b+c");
	CHECK(!from_cookie("xcernere_token=abc"));
	CHECK(!from_cookie("Cernere_token=abc"));
	CHECK(!from_cookie("cernere_token="));
	CHECK(from_cookie("cernere_token=; cernere_token=abc") == "abc");
	CHECK(request_token(headers_of({{"Cookie", "a=1"}, {"Cookie", "cernere_token=abc"}})) == "abc");
}

AEDILIS_TEST(token_cookie_with_a_broken_escape_is_an_error) {
	bool thrown = false;
	try {
		static_cast<void>(from_cookie("cernere_token=%E0%A4%A"));
	} catch (const aedilis::auth::MalformedTokenCookie&) {
		thrown = true;
	}
	CHECK(thrown);
}
