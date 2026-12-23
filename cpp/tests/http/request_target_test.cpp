// Which request targets a signature may cover (auth.md §10.4-8). The accepted ones are unchanged by WHATWG URL.
#include "http/request_target.hpp"

#include <string_view>

#include "support/test.hpp"

using aedilis::http::is_canonical_request_target;

AEDILIS_TEST(canonical_targets_are_accepted) {
	for (const std::string_view target : {"/", "/api/reservations", "/api/reservations/", "/api//x", "/a/.b/..c/d.",
			 "/api/reservations?from=2026-01-01&to=%20", "/a%2Fb", "/a?b?c", "/a?x=`{}|^", "/a|b", "/a?../b"}) {
		CHECK(is_canonical_request_target(target));
	}
}

AEDILIS_TEST(targets_that_url_would_rewrite_are_refused) {
	for (const std::string_view target : {"", "api", "*", "//host/api", "https://ae.example/api", "/a/../b", "/a/.",
			 "/a/./b", "/a/%2e%2E/b", "/a/.%2e", "/a?", "/a#b", "/a?b#c", "/a\\b", "/a b", "/a?b c", "/a\"b", "/a`b",
			 "/a{b}", "/a^b", "/a?b'c", "/a?<b>", "/a\tb", "/\xE3\x81\x82", "/a?\xE3\x81\x82", "/a\x7F"}) {
		CHECK(!is_canonical_request_target(target));
	}
}
