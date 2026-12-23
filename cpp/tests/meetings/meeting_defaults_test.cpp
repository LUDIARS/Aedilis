// server/meetings/settings.json (meetings-session.md §6).
#include "meetings/meeting_defaults.hpp"

#include <filesystem>
#include <string>
#include <utility>

#include "runtime/startup_error.hpp"
#include "support/temporary_directory.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::meetings;
using aedilis::runtime::StartupError;
using portus::Json;

Json settings() {
	return Json::object({{"cernerePublicUrl", ""}, {"discordEnabled", false},
		{"discordBotTokenSecret", "AEDILIS_DISCORD_BOT_TOKEN"}, {"notificationIntervalMs", 15000},
		{"notificationMaxAttempts", 8}});
}

}

AEDILIS_TEST(the_meeting_settings_are_read_from_the_checkout) {
	const aedilis::testing::TemporaryDirectory cwd;
	std::filesystem::create_directories(cwd.path() / "server" / "meetings");
	cwd.write("server/meetings/settings.json", settings().dump());
	const MeetingDefaults defaults = load_meeting_defaults(cwd.path());
	CHECK(defaults.cernere_public_url.empty());
	CHECK(!defaults.is_discord_enabled);
	CHECK(defaults.notice_interval == std::chrono::seconds(15));
	CHECK(defaults.max_notice_attempts == 8);
}

AEDILIS_TEST(unusable_meeting_settings_name_their_key) {
	for (const auto& [key, value] : {std::pair("cernerePublicUrl", Json()), std::pair("discordEnabled", Json("true")),
			 std::pair("discordBotTokenSecret", Json("OTHER_TOKEN")), std::pair("notificationIntervalMs", Json(0)),
			 std::pair("notificationIntervalMs", Json("15000")), std::pair("notificationMaxAttempts", Json(1.5))}) {
		Json changed = settings();
		changed.set(key, value);
		CHECK_THROWS_MESSAGE(read_meeting_defaults(changed), StartupError,
			"[meetings] server/meetings/settings.json: " + std::string(key) + " is missing or invalid");
	}
}

AEDILIS_TEST(missing_meeting_settings_stop_the_start) {
	const aedilis::testing::TemporaryDirectory empty;
	CHECK_THROWS_MESSAGE(load_meeting_defaults(empty.path()), StartupError,
		"[meetings] server/meetings/settings.json: file cannot be opened");
}
