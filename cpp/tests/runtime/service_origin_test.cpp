// Settings that name another service by its origin.
#include "runtime/service_origin.hpp"

#include "support/test.hpp"

using aedilis::runtime::is_loopback;
using aedilis::runtime::parse_service_origin;

AEDILIS_TEST(an_origin_has_no_path_and_no_user) {
	const auto url = parse_service_origin("https://Service.example:8443/");
	CHECK(url.has_value());
	CHECK(url && url->origin() == "https://service.example:8443");
	for (const char* const text : {"", "service", "https://service.example/path", "https://service.example?x",
			"https://service.example/#", "https://user@service.example", "https://service.example\\x"}) {
		CHECK(!parse_service_origin(text));
	}
}

AEDILIS_TEST(only_this_machine_is_loopback) {
	for (const char* const text : {"http://localhost:1", "http://127.0.0.1", "http://[::1]:1"}) {
		const auto url = parse_service_origin(text);
		CHECK(url && is_loopback(*url));
	}
	for (const char* const text : {"http://127.0.0.2", "http://localhost.example"}) {
		const auto url = parse_service_origin(text);
		CHECK(url && !is_loopback(*url));
	}
}
