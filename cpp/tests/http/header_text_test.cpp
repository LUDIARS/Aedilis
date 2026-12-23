// Header values as Node sees them (auth.md §2.3.1, §7.8).
#include "http/header_text.hpp"

#include <string>

#include "support/test.hpp"

namespace http = aedilis::http;

AEDILIS_TEST(latin1_trim_removes_the_no_break_space) {
	CHECK(http::trim_latin1("\xA0\t a b \r\n\xA0") == "a b");
	CHECK(http::trim_latin1(" \t").empty());
	// 0x85 is not \s in JavaScript.
	CHECK(http::trim_latin1("\x85").size() == 1);
}

AEDILIS_TEST(latin1_bytes_become_utf8) {
	CHECK(http::utf8_from_latin1("abc") == "abc");
	CHECK(http::utf8_from_latin1("\xE9\x80\xFF") == "\xC3\xA9\xC2\x80\xC3\xBF");
}

AEDILIS_TEST(repeated_headers_are_joined) {
	portus::Headers headers;
	headers.add("X-Note", "a");
	headers.add("x-note", "b");
	headers.add("x-empty", "");
	headers.add("Cookie", "a=1");
	headers.add("Cookie", "b=2");
	CHECK(http::header_value(headers, "x-note") == "a, b");
	CHECK(!http::header_value(headers, "x-empty"));
	CHECK(!http::header_value(headers, "x-absent"));
	CHECK(http::cookie_header(headers) == "a=1; b=2");
	CHECK(http::cookie_header(portus::Headers()).empty());
}
