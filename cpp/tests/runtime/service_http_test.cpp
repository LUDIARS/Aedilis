// The HTTP behaviour shared by every route, over a loopback socket (runtime.md §2.2–§2.8, stage0-portus.md D-3).
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "auth/token_verifier.hpp"
#include "facility/local_facility_source.hpp"
#include "identity/corpus_manifest.hpp"
#include "persistence/database.hpp"
#include "persistence/value_codec.hpp"
#include "runtime/http_server_options.hpp"
#include "runtime/public_assets.hpp"
#include "runtime/service_routes.hpp"
#include "support/fake_database.hpp"
#include "support/loopback_server.hpp"
#include "support/memory_log_sink.hpp"
#include "support/temporary_directory.hpp"
#include "support/test.hpp"

namespace {

using aedilis::testing::HttpAnswer;

// The service's own routes over a public directory with placeholder files, plus two routes that only tests have.
class ServiceUnderTest {
public:
	ServiceUnderTest() : sink_(std::make_shared<aedilis::testing::MemoryLogSink>()), server_(options()) {}

	[[nodiscard]] HttpAnswer request(std::string_view method, std::string_view target,
		std::string_view extra_headers = {}) const {
		return server_.request(method, target, extra_headers);
	}

	[[nodiscard]] std::vector<portus::LogRecord> logged() const { return sink_->records(); }

private:
	portus::HttpServerOptions options() {
		for (const portus::StaticFile& asset : aedilis::runtime::public_assets()) {
			public_root_.write(asset.path, "content of " + asset.path);
		}
		aedilis::runtime::ServiceSettings settings;
		auto database = std::make_shared<aedilis::persistence::Database>(std::make_shared<aedilis::testing::FakePool>(
			[](const portus::DbQuery&, portus::DbResult& result) {
				aedilis::testing::answer(result, {{"healthy", aedilis::persistence::kOidInt4}}, {{"1"}});
			}));
		// Without keys no token is accepted.
		auto tokens = std::make_shared<const aedilis::auth::TokenVerifier>(
			std::make_shared<const portus::PasetoKeyRing>(), "https://ae.example", aedilis::auth::UserIds{});
		auto facilities = std::make_shared<const aedilis::facility::LocalFacilitySource>(
			std::vector<aedilis::facility::Facility>());
		const portus::Logger log("app", portus::LogLevel::Info, {sink_});
		// No request of these tests gets past the login, so nothing is announced and Cernere is never asked.
		const aedilis::runtime::RouteServices services{.database = std::move(database), .tokens = std::move(tokens),
			.facilities = std::move(facilities), .booking_context_secret = {},
			.notify_attendance = [](const aedilis::checkin::AttendanceEvent&) {},
			.ask_cernere = [](std::string_view, std::string_view, const portus::Json&) { return portus::Json(); },
			.log = log};
		auto routes = aedilis::runtime::service_routes(settings, services, public_root_.path());
		routes.emplace_back("GET", "/test/failure",
			[](portus::RequestContext&) -> portus::Reply { throw std::runtime_error("private value"); });
		routes.emplace_back("POST", "/test/body", [](portus::RequestContext&) { return portus::Reply(204); });
		return aedilis::runtime::service_http_options(std::move(routes), aedilis::runtime::service_admission(services),
			portus::Logger("http", portus::LogLevel::Warn, {sink_}), log);
	}

	aedilis::testing::TemporaryDirectory public_root_;
	std::shared_ptr<aedilis::testing::MemoryLogSink> sink_;
	aedilis::testing::LoopbackServer server_;
};

bool allows_any_origin(const HttpAnswer& answer) {
	return answer.headers.get("access-control-allow-origin") == "*" && answer.headers.count("vary") == 0;
}

}

AEDILIS_TEST(http_health_and_manifest_use_the_content_type_of_hono) {
	const ServiceUnderTest service;
	const HttpAnswer health = service.request("GET", "/api/health");
	CHECK(health.status == 200);
	CHECK(health.headers.get("content-type") == "application/json");
	CHECK(allows_any_origin(health));
	const HttpAnswer manifest = service.request("GET", aedilis::identity::kCorpusManifestPath);
	CHECK(manifest.status == 200);
	CHECK(manifest.headers.get("content-type") == "application/json");
	CHECK(manifest.body == aedilis::identity::corpus_manifest_json());
}

AEDILIS_TEST(http_me_requires_a_login) {
	const ServiceUnderTest service;
	const HttpAnswer missing = service.request("GET", "/api/me");
	CHECK(missing.status == 401);
	CHECK(missing.headers.get("content-type") == "application/json");
	CHECK(missing.body == R"({"error":"unauthorized"})");
	CHECK(allows_any_origin(missing));
	const HttpAnswer refused = service.request("GET", "/api/me", "Authorization: Bearer v4.public.unknown\r\n");
	CHECK(refused.status == 401);
	CHECK(refused.body == R"({"error":"invalid_token"})");
}

// test/routes.test.ts: the login comes before everything else, also before looking for the reservation.
AEDILIS_TEST(http_facilities_and_reservations_require_a_login) {
	const ServiceUnderTest service;
	constexpr std::string_view kEmptyBody = "Content-Length: 0\r\n";
	for (const std::string_view path : {"/api/facilities", "/api/facilities/room-a", "/api/reservations",
			"/api/reservations/mine", "/api/reservations/capabilities"}) {
		CHECK(service.request("GET", path).status == 401);
	}
	CHECK(service.request("POST", "/api/facilities/room-a/overlap", kEmptyBody).status == 401);
	CHECK(service.request("POST", "/api/reservations", kEmptyBody).status == 401);
	CHECK(service.request("PATCH", "/api/reservations/some-id", kEmptyBody).status == 401);
	const HttpAnswer refused = service.request("DELETE", "/api/reservations/some-id");
	CHECK(refused.status == 401);
	CHECK(refused.body == R"({"error":"unauthorized"})");
	CHECK(refused.headers.get("cache-control") == "private, no-store");
}

AEDILIS_TEST(http_unknown_reservation_paths_are_not_cached) {
	const ServiceUnderTest service;
	for (const std::string_view path : {"/api/reservations/some-id", "/api/reservations/", "/api/reservations/a/b?x=1"}) {
		const HttpAnswer answer = service.request("GET", path);
		CHECK(answer.status == 404);
		CHECK(answer.body == R"({"error":"not_found"})");
		CHECK(answer.headers.get("cache-control") == "private, no-store");
	}
	CHECK(service.request("GET", "/api/reservationsx").headers.count("cache-control") == 0);
}

AEDILIS_TEST(http_reservation_bodies_are_limited_to_64_kib) {
	const ServiceUnderTest service;
	const HttpAnswer answer = service.request("POST", "/api/reservations", "Content-Length: 65537\r\n");
	CHECK(answer.status == 413);
	CHECK(answer.headers.get("cache-control") == "private, no-store");
}

// test/routes.test.ts and test/gps-checkin-route.test.ts: nothing of the check-in is open to the public.
AEDILIS_TEST(http_checkin_requires_a_login_or_a_gateway) {
	const ServiceUnderTest service;
	constexpr std::string_view kJsonBody = "Content-Type: application/json\r\nContent-Length: 0\r\n";
	for (const std::string_view path : {"/api/checkin/verify", "/api/checkin/gps", "/api/admin/gateways"}) {
		const HttpAnswer answer = service.request("POST", path, kJsonBody);
		CHECK(answer.status == 401);
		CHECK(answer.body == R"({"error":"unauthorized"})");
	}
	for (const std::string_view path : {"/api/checkin/mine", "/api/checkin", "/api/admin/gateways"}) {
		CHECK(service.request("GET", path).status == 401);
	}
	for (const std::string_view path : {"/api/checkin/gateway-verify", "/api/checkin/events-summary"}) {
		const HttpAnswer answer = service.request("POST", path, kJsonBody);
		CHECK(answer.status == 401);
		CHECK(answer.body == R"({"error":"unauthorized","code":"GATEWAY_TOKEN_REQUIRED"})");
	}
}

AEDILIS_TEST(http_checkin_bodies_are_limited) {
	const ServiceUnderTest service;
	const HttpAnswer json = service.request("POST", "/api/checkin/verify", "Content-Length: 65537\r\n");
	CHECK(json.status == 413);
	CHECK(json.body == R"({"error":"payload_too_large"})");
	// Who may not check in does not learn anything about the photo, and it is not received.
	CHECK(service.request("POST", "/api/checkin/gps", "Content-Length: 10551297\r\n").status == 401);
}

AEDILIS_TEST(http_head_answers_like_get_without_a_body) {
	const ServiceUnderTest service;
	const HttpAnswer head = service.request("HEAD", "/api/health");
	CHECK(head.status == 200);
	CHECK(head.body.empty());
	CHECK(service.request("HEAD", "/index.html").status == 200);
}

AEDILIS_TEST(http_unknown_paths_are_404) {
	const ServiceUnderTest service;
	for (const std::string_view path : {"/api/nonexistent", "/api/health/", "/api/?x=1"}) {
		const HttpAnswer answer = service.request("GET", path);
		CHECK(answer.status == 404);
		CHECK(answer.headers.get("content-type") == "application/json");
		CHECK(answer.body == R"({"error":"not_found"})");
		CHECK(allows_any_origin(answer));
	}
	for (const std::string_view path : {"/unknown", "/api", "//index.html", "/src/app.ts", "/%2e%2e/package.json"}) {
		const HttpAnswer answer = service.request("GET", path);
		CHECK(answer.status == 404);
		CHECK(answer.body == "404 Not Found");
	}
}

AEDILIS_TEST(http_preflight_answers_for_paths_in_the_table) {
	const ServiceUnderTest service;
	const HttpAnswer plain = service.request("OPTIONS", "/api/health");
	CHECK(plain.status == 204);
	CHECK(plain.body.empty());
	CHECK(plain.headers.get("access-control-allow-methods") == "GET,POST,PATCH,DELETE,OPTIONS");
	CHECK(plain.headers.count("access-control-allow-headers") == 0);
	CHECK(allows_any_origin(plain));
	const HttpAnswer with_headers =
		service.request("OPTIONS", "/api/health", "Access-Control-Request-Headers: authorization , content-type\r\n");
	CHECK(with_headers.status == 204);
	CHECK(with_headers.headers.get("access-control-allow-headers") == "authorization,content-type");
	CHECK(service.request("OPTIONS", "/api/nonexistent").status == 404);
}

AEDILIS_TEST(http_unhandled_errors_are_500_and_logged_without_their_message) {
	const ServiceUnderTest service;
	const HttpAnswer answer = service.request("GET", "/test/failure");
	CHECK(answer.status == 500);
	CHECK(answer.headers.get("content-type") == "text/plain; charset=UTF-8");
	CHECK(answer.body == "Internal Server Error");
	CHECK(allows_any_origin(answer));
	const auto records = service.logged();
	CHECK(records.size() == 1);
	for (const portus::LogRecord& record : records) CHECK(!portus::format_json(record).contains("private"));
}

AEDILIS_TEST(http_bodies_over_the_default_limit_are_413) {
	const ServiceUnderTest service;
	const HttpAnswer answer = service.request("POST", "/test/body", "Content-Length: 1048577\r\n");
	CHECK(answer.status == 413);
	CHECK(answer.body == "Payload Too Large");
}

AEDILIS_TEST(http_assets_are_served_with_their_headers) {
	const ServiceUnderTest service;
	const HttpAnswer root = service.request("GET", "/");
	CHECK(root.status == 200);
	CHECK(root.headers.get("content-type") == "text/html; charset=utf-8");
	CHECK(root.body == "content of index.html");
	CHECK(root.headers.count("cache-control") == 0);
	CHECK(root.headers.count("last-modified") == 1);
	for (const std::string_view path : {"/checkin.html", "/checkin.js?v=1"}) {
		CHECK(service.request("GET", path).headers.get("cache-control") == "no-store");
	}
	CHECK(service.request("GET", "/checkin.js.map").headers.count("cache-control") == 0);
	CHECK(service.request("POST", "/index.html").status == 404);
	const HttpAnswer part = service.request("GET", "/index.html", "Range: bytes=0-6\r\n");
	CHECK(part.status == 206);
	CHECK(part.body == "content");
}

AEDILIS_TEST(missing_assets_stop_the_start) {
	const aedilis::testing::TemporaryDirectory empty;
	bool refused = false;
	try {
		static_cast<void>(aedilis::runtime::public_asset_routes(empty.path()));
	} catch (const std::invalid_argument&) {
		refused = true;
	}
	CHECK(refused);
}
