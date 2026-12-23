// Settings resolved from the environment (runtime.md §6.1).
#include "runtime/service_settings.hpp"

#include <filesystem>
#include <string>

#include "runtime/listen_port.hpp"
#include "runtime/setting_path.hpp"
#include "runtime/startup_error.hpp"
#include "support/test.hpp"

namespace {

using aedilis::runtime::Environment;
using aedilis::runtime::StartupError;

}

AEDILIS_TEST(port_follows_javascript_number) {
	using aedilis::runtime::configured_port;
	CHECK(configured_port(std::nullopt) == 17502);
	CHECK(configured_port("8080") == 8080);
	CHECK(configured_port(" 8080\n") == 8080);
	CHECK(configured_port("") == 0);
	CHECK(configured_port("-0") == 0);
	CHECK(configured_port("0x445E") == 17502);
	CHECK(configured_port("1.7502e4") == 17502);
	CHECK(configured_port("65535") == 65535);
}

AEDILIS_TEST(port_outside_the_range_stops_the_start) {
	for (const std::string value : {"65536", "-1", "80.5", "port", "80 81", "Infinity", "1e400"}) {
		CHECK_THROWS_MESSAGE(aedilis::runtime::configured_port(value), StartupError,
			aedilis::runtime::kInvalidPortMessage);
	}
	CHECK_THROWS_MESSAGE(aedilis::runtime::configured_port(std::string(65, '0')), StartupError,
		aedilis::runtime::kInvalidPortMessage);
}

AEDILIS_TEST(admin_ids_are_split_trimmed_and_unique) {
	using aedilis::runtime::AdminIds;
	using aedilis::runtime::parse_admin_ids;
	CHECK(parse_admin_ids("").empty());
	CHECK(parse_admin_ids(" , ,").empty());
	CHECK((parse_admin_ids(" a ,b,,a,\tc\n") == AdminIds{"a", "b", "c"}));
}

AEDILIS_TEST(admin_ids_beyond_the_limit_stop_the_start) {
	const std::string at_limit(aedilis::runtime::kMaxAdminIds - 1, ',');
	CHECK(aedilis::runtime::parse_admin_ids(at_limit).empty());
	CHECK_THROWS_MESSAGE(aedilis::runtime::parse_admin_ids(at_limit + ","), StartupError,
		aedilis::runtime::kTooManyAdminIdsMessage);
}

AEDILIS_TEST(setting_paths_resolve_against_the_working_directory) {
	using aedilis::runtime::resolve_setting_path;
	const std::filesystem::path cwd = std::filesystem::temp_directory_path().lexically_normal() / "checkout";
	CHECK(resolve_setting_path(std::nullopt, cwd, "data") == cwd / "data");
	CHECK(resolve_setting_path("", cwd, "data") == cwd / "data");
	CHECK(resolve_setting_path(" \t", cwd, "data") == cwd / "data");
	CHECK(resolve_setting_path("var/../store/", cwd, "data") == cwd / "store");
	CHECK(resolve_setting_path((cwd / "elsewhere").string(), cwd, "data") == cwd / "elsewhere");
}

AEDILIS_TEST(settings_trim_values_and_keep_absent_gateway_null) {
	const Environment env({
		{"CERNERE_BASE_URL", " http://127.0.0.1:8080/ "},
		{"AEDILIS_PUBLIC_URL", "https://ae.example\n"},
		{"CERNERE_PROJECT_CLIENT_ID", " client "},
		{"CERNERE_PROJECT_CLIENT_SECRET", "secret"},
		{"AEDILIS_ADMIN_IDS", "one,two"},
		{"AEDILIS_DEFAULT_GATEWAY_URL", "  "},
	});
	const std::filesystem::path cwd = std::filesystem::temp_directory_path().lexically_normal() / "checkout";
	const auto settings = aedilis::runtime::resolve_service_settings(env, cwd);
	CHECK(settings.port == 17502);
	CHECK(settings.cernere_base_url == "http://127.0.0.1:8080/");
	CHECK(settings.cernere_origin == "http://127.0.0.1:8080");
	CHECK(settings.audience == "https://ae.example");
	CHECK(settings.cernere_client_id == "client");
	CHECK(settings.admin_ids.size() == 2);
	CHECK(!settings.default_gateway_url);
	CHECK(settings.data_dir == cwd / "data");
	CHECK(settings.facilities_path == cwd / "facilities.json");
}

AEDILIS_TEST(settings_of_the_checkin) {
	using aedilis::checkin::Assurance;
	using aedilis::checkin::CheckinPolicy;
	Environment::Entries values{
		{"CERNERE_BASE_URL", "http://127.0.0.1:8080"},
		{"AEDILIS_PUBLIC_URL", "https://ae.example"},
		{"CERNERE_PROJECT_CLIENT_ID", "client"},
		{"CERNERE_PROJECT_CLIENT_SECRET", "secret"},
	};
	const std::filesystem::path cwd = std::filesystem::temp_directory_path().lexically_normal() / "checkout";
	CHECK(aedilis::runtime::resolve_service_settings(Environment(values), cwd).checkin_policy == CheckinPolicy());
	values["CHECKIN_MIN_ASSURANCE"] = "high";
	values["CHECKIN_PASSKEY_STREAK_WARN"] = "3";
	CHECK(aedilis::runtime::resolve_service_settings(Environment(values), cwd).checkin_policy
		== (CheckinPolicy{Assurance::High, 3}));
}
