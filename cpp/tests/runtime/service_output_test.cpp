// What the service writes: the startup banner, console lines and unhandled errors; and how long a stop waits.
#include <memory>
#include <stdexcept>
#include <string>

#include "persistence/db_error.hpp"
#include "runtime/console_line_sink.hpp"
#include "runtime/drain_timeout.hpp"
#include "runtime/service_log.hpp"
#include "runtime/startup_banner.hpp"
#include "runtime/unhandled_error_guard.hpp"
#include "runtime/utf8_path.hpp"
#include "support/memory_log_sink.hpp"
#include "support/test.hpp"

namespace {

using aedilis::runtime::drain_timeout_ms;

static_assert(drain_timeout_ms(portus::StopReason::Interrupt) == 30000);
static_assert(drain_timeout_ms(portus::StopReason::Terminate) == 30000);
static_assert(drain_timeout_ms(portus::StopReason::Close) == 3000);
static_assert(drain_timeout_ms(portus::StopReason::Shutdown) == 3000);

}

AEDILIS_TEST(startup_banner_has_the_lines_of_node) {
	aedilis::runtime::ServiceSettings settings;
	settings.port = 0;
	settings.data_dir = aedilis::runtime::path_from_utf8("data");
	settings.facilities_path = aedilis::runtime::path_from_utf8("facilities.json");
	settings.cernere_base_url = "http://127.0.0.1:8080";
	settings.audience = "https://ae.example";
	settings.cernere_client_id = "client";
	settings.admin_ids = {"one", "two"};
	const std::vector<std::string> expected = {
		"[aedilis] listening on http://localhost:40123",
		"[aedilis] data dir: data",
		"[aedilis] database backend: postgres",
		"[aedilis] facilities: facilities.json",
		"[aedilis] cernere: http://127.0.0.1:8080",
		"[aedilis] audience: https://ae.example",
		"[aedilis] admin user ids: 2",
		"[aedilis] cernere project client: starting (client_id=client)",
	};
	CHECK(aedilis::runtime::startup_banner(settings, 40123) == expected);
}

AEDILIS_TEST(console_line_is_the_message_then_fields) {
	portus::LogRecord record;
	record.msg = "[aedilis] started";
	record.fields = portus::Json::object();
	CHECK(aedilis::runtime::console_line(record) == "[aedilis] started\n");
	record.fields = portus::Json::object({{"status", 500}});
	CHECK(aedilis::runtime::console_line(record) == "[aedilis] started {\"status\":500}\n");
}

AEDILIS_TEST(http_log_drops_records_below_warn) {
	const auto sink = std::make_shared<aedilis::testing::MemoryLogSink>();
	const auto logs = aedilis::runtime::make_service_logs({sink});
	logs.http.info("http server listening");
	logs.http.warn("kept");
	logs.app.info("also kept");
	const auto records = sink->records();
	CHECK(records.size() == 2);
	CHECK(records.size() == 2 && records[0].msg == "kept" && records[1].msg == "also kept");
}

AEDILIS_TEST(unhandled_errors_are_described_without_their_message) {
	const auto describe = [](const auto& error) {
		try {
			throw error;
		} catch (...) {
			return aedilis::runtime::describe_current_exception();
		}
	};
	const std::string plain = describe(std::runtime_error("private value"));
	CHECK(plain.starts_with("[aedilis] unhandled request error: "));
	CHECK(!plain.contains("private"));
	CHECK(describe(aedilis::persistence::DatabaseError("42P01"))
		== "[aedilis] unhandled request error: Database operation failed (DATABASE_UNAVAILABLE sqlstate=42P01)");
}
