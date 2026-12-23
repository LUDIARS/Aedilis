// The settings of the meetings from the environment (test/google-oauth-config.test.ts; meetings-session.md §6).
#include "meetings/meeting_config.hpp"

#include <string>
#include <utility>

#include "runtime/startup_error.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::meetings;
using aedilis::runtime::Environment;
using aedilis::runtime::StartupError;

// The variables the service always has, and the given ones in addition or instead.
MeetingConfig read(Environment::Entries variables = {}, const MeetingDefaults& defaults = {}) {
	variables.merge(Environment::Entries{
		{"AEDILIS_PUBLIC_URL", "https://ae.example/"},
		{"CERNERE_BASE_URL", "http://127.0.0.1:8080"},
		{"CERNERE_PROJECT_CLIENT_ID", "aedilis-client"},
	});
	return read_meeting_config(Environment(std::move(variables)), defaults);
}

MeetingConfig read_with(const std::string& name, const std::string& value) {
	return read({{name, value}});
}

std::optional<DiscordHandoffConfig> read_handoff(const std::string& concordia_url, const std::string& guild_id) {
	return read({{"AEDILIS_DISCORD_HANDOFF_ENABLED", "true"}, {"CONCORDIA_URL", concordia_url},
		{"AEDILIS_DISCORD_GUILD_ID", guild_id}}).discord_handoff;
}

constexpr const char* kGuild = "123456789012345678";

}

AEDILIS_TEST(the_meetings_work_without_discord) {
	const MeetingConfig config = read({{"AEDILIS_DISCORD_ENABLED", "false"},
		{"AEDILIS_DISCORD_HANDOFF_ENABLED", "false"}, {"AEDILIS_GOOGLE_CLIENT_ID", " shared-client "}});
	CHECK(config.public_origin == "https://ae.example");
	CHECK(config.is_https);
	CHECK(config.cernere_client_id == "aedilis-client");
	CHECK(config.google_client_id == "shared-client");
	CHECK(!config.sends_notices);
	CHECK(!config.discord_handoff);
}

AEDILIS_TEST(the_environment_wins_over_the_file) {
	const MeetingDefaults defaults{.cernere_public_url = "https://file.example", .is_discord_enabled = true,
		.notice_interval = std::chrono::seconds(15), .max_notice_attempts = 8};
	const MeetingConfig from_file = read({{"AEDILIS_DISCORD_BOT_TOKEN", "token"}}, defaults);
	CHECK(from_file.sends_notices);
	CHECK(from_file.cernere_public_url == "https://file.example");
	const MeetingConfig config = read(
		{{"AEDILIS_DISCORD_ENABLED", "false"}, {"AEDILIS_CERNERE_PUBLIC_URL", "https://cernere.example"}}, defaults);
	CHECK(!config.sends_notices);
	CHECK(config.cernere_public_url == "https://cernere.example");
	CHECK(config.max_notice_attempts == 8);
}

AEDILIS_TEST(notices_need_a_bot) {
	CHECK_THROWS_MESSAGE(read_with("AEDILIS_DISCORD_ENABLED", "true"), StartupError,
		"Discord enabled without AEDILIS_DISCORD_BOT_TOKEN");
	CHECK_THROWS_MESSAGE(read_with("AEDILIS_DISCORD_ENABLED", ""), StartupError,
		"AEDILIS_DISCORD_ENABLED must be true or false");
}

AEDILIS_TEST(the_handoff_needs_concordia_and_a_server) {
	const std::optional<DiscordHandoffConfig> handoff = read_handoff("http://127.0.0.1:1234/", kGuild);
	CHECK(handoff && handoff->concordia_origin == "http://127.0.0.1:1234");
	CHECK(handoff && handoff->guild_id == kGuild);
	CHECK(read_handoff("https://concordia.example", kGuild).has_value());
	for (const char* const url : {"http://concordia.example", "https://concordia.example/path", "concordia"}) {
		CHECK_THROWS_MESSAGE(read_handoff(url, kGuild), StartupError,
			"Discord handoff issuer must be an HTTPS or loopback HTTP origin");
	}
	for (const auto& [url, guild] : {std::pair("https://concordia.example", "guild"), std::pair("", kGuild)}) {
		CHECK_THROWS_MESSAGE(read_handoff(url, guild), StartupError,
			"Discord handoff requires CONCORDIA_URL and AEDILIS_DISCORD_GUILD_ID");
	}
}

AEDILIS_TEST(addresses_must_be_http_without_credentials) {
	for (const char* const url : {"", "ftp://ae.example", "https://user@ae.example"}) {
		CHECK_THROWS_MESSAGE(read_with("AEDILIS_PUBLIC_URL", url), StartupError,
			"Meeting integration URLs must be HTTP(S), without credentials");
	}
	CHECK(!read_with("AEDILIS_PUBLIC_URL", "http://localhost:17502").is_https);
}
