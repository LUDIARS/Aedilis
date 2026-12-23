#include "meetings/meeting_defaults.hpp"

#include <cmath>
#include <cstddef>
#include <stdexcept>

#include "http/external_json.hpp"
#include "portus/text.hpp"
#include "runtime/environment_names.hpp"
#include "runtime/small_file.hpp"
#include "runtime/startup_error.hpp"

namespace aedilis::meetings {

namespace {

constexpr std::string_view kFileName = "server/meetings/settings.json";
constexpr std::size_t kMaxFileBytes = 64 * 1024;
constexpr http::JsonLimits kFileLimits{.max_bytes = 3 * kMaxFileBytes, .max_values = 256, .max_depth = 8};
constexpr int kMaxIntervalMs = 24 * 60 * 60 * 1000;
constexpr int kMaxAttempts = 1000;

[[noreturn]] void refuse(std::string_view problem) {
	throw runtime::StartupError("[meetings] " + std::string(kFileName) + ": " + std::string(problem));
}

[[noreturn]] void refuse_key(std::string_view key) {
	refuse(std::string(key) + " is missing or invalid");
}

int read_count(const portus::Json& settings, std::string_view key, int max) {
	const double value = settings.at(key).as_number();
	if (!(value >= 1) || value > max || std::trunc(value) != value) refuse_key(key);
	return static_cast<int>(value);
}

}

MeetingDefaults read_meeting_defaults(const portus::Json& settings) {
	const portus::Json& public_url = settings.at("cernerePublicUrl");
	if (!public_url.is_string()) refuse_key("cernerePublicUrl");
	const portus::Json& is_discord_enabled = settings.at("discordEnabled");
	if (!is_discord_enabled.is_bool()) refuse_key("discordEnabled");
	// The C++ service reads only the variables it lists, so another name for the token cannot be chosen here.
	if (settings.at("discordBotTokenSecret").as_string() != runtime::kEnvDiscordBotToken) {
		refuse_key("discordBotTokenSecret");
	}
	return {
		.cernere_public_url = public_url.as_string(),
		.is_discord_enabled = is_discord_enabled.as_bool(),
		.notice_interval = std::chrono::milliseconds(read_count(settings, "notificationIntervalMs", kMaxIntervalMs)),
		.max_notice_attempts = read_count(settings, "notificationMaxAttempts", kMaxAttempts),
	};
}

MeetingDefaults load_meeting_defaults(const std::filesystem::path& cwd) {
	portus::Json settings;
	try {
		const std::string bytes = runtime::read_small_file(cwd / kFileName, kMaxFileBytes);
		settings = http::parse_external_json(portus::utf8_decode_lossy(bytes), kFileLimits);
	} catch (const std::runtime_error& error) {
		refuse(error.what());
	}
	return read_meeting_defaults(settings);
}

}
