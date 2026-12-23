// Where GLab may have Google send people (meet.md §7.1, §7.2, §9.4-4).
#include "meet/redirect_uris.hpp"

#include <string>

#include "support/refusal.hpp"
#include "support/test.hpp"

namespace {

using aedilis::meet::parse_redirect_uris;
using aedilis::meet::require_redirect_uri;
using aedilis::testing::refusal_of;

const std::string kGlab = "https://glab.example/api/x/facility/meet/oauth/callback";

constexpr const char* kNotAllowed = "403 この戻り先からのGoogle認可は許可されていません";
constexpr const char* kNotAnAddress = "400 戻り先が不正です";

std::string refusal_to(const std::string& uri) {
	return refusal_of([&uri] { return require_redirect_uri({kGlab}, uri); });
}

}

AEDILIS_TEST(redirect_list_keeps_exact_addresses) {
	CHECK(parse_redirect_uris("").empty());
	const std::string list = " " + kGlab + ", http://127.0.0.1:5187/cb ,http://glab.example/cb,"
		"https://a.example/cb?x=1,nope, " + kGlab;
	CHECK((parse_redirect_uris(list) == std::vector<std::string>{kGlab, "http://127.0.0.1:5187/cb"}));
}

AEDILIS_TEST(redirect_list_writes_an_address_in_one_way) {
	CHECK((parse_redirect_uris("HTTPS://GLab.Example:443/cb,http://[::1]:80/cb,http://localhost")
		== std::vector<std::string>{"https://glab.example/cb", "http://[::1]/cb", "http://localhost/"}));
}

AEDILIS_TEST(redirect_list_drops_what_could_mean_another_address) {
	for (const char* const item : {"https://user@a.example/cb", "https://a.example/cb#part", "https://a.example/b/../cb",
		"https://a.example\\cb", "https://a.example/c b", "https://%61.example/cb", "ftp://a.example/cb"}) {
		CHECK(parse_redirect_uris(item).empty());
	}
}

AEDILIS_TEST(only_a_listed_address_is_allowed) {
	CHECK(require_redirect_uri({kGlab}, kGlab) == kGlab);
	CHECK(require_redirect_uri({kGlab}, " HTTPS://GLAB.example:443/api/x/facility/meet/oauth/callback\n") == kGlab);
	CHECK(refusal_to("https://evil.example/cb") == kNotAllowed);
	CHECK(refusal_to(kGlab + "/") == kNotAllowed);
	CHECK(refusal_to(kGlab + "?next=1") == kNotAllowed);
	CHECK(refusal_to(kGlab + "#part") == kNotAllowed);
	CHECK(refusal_to("https://me@glab.example/api/x/facility/meet/oauth/callback") == kNotAllowed);
	CHECK(refusal_to("") == kNotAnAddress);
	CHECK(refusal_to("/api/x/facility/meet/oauth/callback") == kNotAnAddress);
	CHECK(refusal_of([] { return require_redirect_uri({}, kGlab); }) == kNotAllowed);
}
