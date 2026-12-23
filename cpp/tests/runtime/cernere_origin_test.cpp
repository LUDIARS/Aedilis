// Which CERNERE_BASE_URL the service can use (auth.md §4.4, §10.4-14).
#include "runtime/cernere_origin.hpp"

#include <string_view>

#include "runtime/startup_error.hpp"
#include "support/test.hpp"

using aedilis::runtime::cernere_origin;
using aedilis::runtime::StartupError;

AEDILIS_TEST(cernere_origin_is_a_loopback_http_address) {
	CHECK(cernere_origin("http://127.0.0.1:8080") == "http://127.0.0.1:8080");
	CHECK(cernere_origin("http://127.0.0.1:8080/") == "http://127.0.0.1:8080");
	CHECK(cernere_origin("http://LOCALHOST:80") == "http://localhost");
	CHECK(cernere_origin("http://[::1]:8080") == "http://[::1]:8080");
}

AEDILIS_TEST(cernere_over_https_is_not_supported) {
	CHECK_THROWS_MESSAGE(cernere_origin("https://cernere.example.com"), StartupError,
		aedilis::runtime::kUnsupportedCernereHttpsMessage);
}

AEDILIS_TEST(other_cernere_addresses_stop_the_start) {
	for (const std::string_view value : {"", "cernere", "ws://127.0.0.1:8080", "http://cernere.example.com",
			 "http://127.0.0.2:8080", "http://localhost.example", "http://user@localhost", "http://localhost/api",
			 "http://localhost//", "http://localhost/?", "http://localhost/#", "http://localhost\\x"}) {
		CHECK_THROWS_MESSAGE(cernere_origin(value), StartupError, aedilis::runtime::kInvalidCernereOriginMessage);
	}
}
