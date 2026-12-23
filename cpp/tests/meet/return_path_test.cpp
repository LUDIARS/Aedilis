// Where an authorization goes on (meet.md §2.2.1, §7.5).
#include "meet/return_path.hpp"

#include <string>

#include "support/test.hpp"

using namespace aedilis::meet;

AEDILIS_TEST(people_return_to_their_meeting_or_to_the_list) {
	const std::string page = "/meeting/0F8FAD5B-d9cb-469f-a165-70867728950e";
	CHECK(page_return_path(page) == page);
	for (const std::string& other : {std::string(), std::string("/"), std::string("//evil.example"), page + "/",
		page + "?x=1", std::string("/meeting/short"), "https://evil.example" + page}) {
		CHECK(page_return_path(other) == "/meetings");
	}
}

AEDILIS_TEST(glab_and_our_pages_use_different_return_paths) {
	const std::string path = glab_return_path("https://glab.example/cb");
	CHECK(path == "external:glab:https://glab.example/cb");
	CHECK(glab_redirect_uri(path) == "https://glab.example/cb");
	CHECK(is_external_return(path));
	CHECK(is_external_return("external:other:https://other.example/cb"));
	CHECK(!glab_redirect_uri("external:other:https://other.example/cb"));
	CHECK(!glab_redirect_uri("/meetings"));
	CHECK(!is_external_return("/meetings"));
}
