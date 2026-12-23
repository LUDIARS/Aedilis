// The settings of managed Meet (meet.md §6, §9.6).
#include "meet/meet_config.hpp"

#include <string>
#include <utility>
#include <vector>

#include "support/test.hpp"

using aedilis::meet::MeetConfig;
using aedilis::meet::read_meet_config;
using aedilis::runtime::Environment;

AEDILIS_TEST(managed_meet_uses_the_shared_google_client) {
	const MeetConfig config = read_meet_config(Environment({
		{"AEDILIS_GOOGLE_CLIENT_ID", " shared-client "},
		{"AEDILIS_GOOGLE_CLIENT_SECRET", " server-only-secret "},
	}), "https://ae.example");
	CHECK(config.client_id == "shared-client");
	CHECK(config.client_secret == "server-only-secret");
	CHECK(config.is_configured());
	CHECK(config.is_https());
	CHECK(config.callback_uri() == "https://ae.example/api/meet/oauth/callback");
	CHECK(config.glab_redirect_uris.empty());
}

AEDILIS_TEST(managed_meet_starts_without_google) {
	const MeetConfig config = read_meet_config(Environment({
		{"AEDILIS_GOOGLE_CLIENT_ID", "id"},
		{"GOOGLE_CLIENT_SECRET", "of another service"},
	}), "http://localhost:17502");
	CHECK(!config.is_configured());
	CHECK(!config.is_https());
}

AEDILIS_TEST(the_earlier_name_of_the_redirect_list_counts_only_alone) {
	const auto uris = [](Environment::Entries entries) {
		return read_meet_config(Environment(std::move(entries)), "https://ae.example").glab_redirect_uris;
	};
	const std::vector<std::string> old_list = {"https://old.example/cb"};
	const std::vector<std::string> new_list = {"https://new.example/cb"};
	CHECK(uris({{"AEDILIS_MEET_EXTERNAL_REDIRECT_URIS", "https://old.example/cb"}}) == old_list);
	CHECK(uris({{"AEDILIS_MEET_EXTERNAL_REDIRECT_URIS", "https://old.example/cb"},
		{"AEDILIS_MEET_GLAB_REDIRECT_URIS", "https://new.example/cb"}}) == new_list);
	CHECK(uris({{"AEDILIS_MEET_EXTERNAL_REDIRECT_URIS", "https://old.example/cb"},
		{"AEDILIS_MEET_GLAB_REDIRECT_URIS", ""}}).empty());
}
