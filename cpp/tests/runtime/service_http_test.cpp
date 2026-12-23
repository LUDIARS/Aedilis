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
#include "support/meet_fixture.hpp"
#include "support/meeting_fixture.hpp"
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
		std::string_view extra_headers = {}, std::string_view body = {}) const {
		return server_.request(method, target, extra_headers, body);
	}

	[[nodiscard]] std::vector<portus::LogRecord> logged() const { return sink_->records(); }

private:
	portus::HttpServerOptions options() {
		for (const portus::StaticFile& asset : aedilis::runtime::public_assets()) {
			public_root_.write(asset.path, "content of " + asset.path);
		}
		for (const std::string file : {"meetings.html", "meetings.js", "meetings.css", "meetings-controls.css"}) {
			public_root_.write(file, "content of " + file);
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
		// No request of these tests gets past the login, so nothing is announced. Cernere is asked only about
		// delegations, and confirms none.
		const aedilis::runtime::RouteServices services{.database = std::move(database), .tokens = std::move(tokens),
			.facilities = std::move(facilities), .booking_context_secret = {},
			.notify_attendance = [](const aedilis::checkin::AttendanceEvent&) {},
			.ask_cernere = [](std::string_view, std::string_view, const portus::Json&) { return portus::Json(); },
			.ask_authority = [](std::string_view, const portus::Json&) { return portus::Json(); },
			.meetings = meetings_.services, .meet = meet_.services, .log = log};
		auto routes = aedilis::runtime::service_routes(settings, services, public_root_.path());
		routes.emplace_back("GET", "/test/failure",
			[](portus::RequestContext&) -> portus::Reply { throw std::runtime_error("private value"); });
		routes.emplace_back("POST", "/test/body", [](portus::RequestContext&) { return portus::Reply(204); });
		return aedilis::runtime::service_http_options(std::move(routes), aedilis::runtime::service_admission(services),
			portus::Logger("http", portus::LogLevel::Warn, {sink_}), log);
	}

	aedilis::testing::TemporaryDirectory public_root_;
	aedilis::testing::MeetingFixture meetings_;
	aedilis::testing::MeetFixture meet_;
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

// glab.md §2.2, §2.4: nothing below the path of GLab is open to anybody else, and nobody learns what exists there.
AEDILIS_TEST(http_glab_paths_are_exact_and_need_a_delegation) {
	const ServiceUnderTest service;
	for (const std::string_view path : {"", "/", "/unknown", "/meetings/", "/meetings/config", "/reservations/public",
			 "/meet/oauth/callback", "/meetings/not-an-id"}) {
		const HttpAnswer answer = service.request("GET", "/api/integrations/glab" + std::string(path));
		CHECK(answer.status == 403);
		CHECK(answer.body == R"({"error":"unclassified_glab_operation"})");
		CHECK(answer.headers.get("cache-control") == "private, no-store");
	}
	CHECK(service.request("HEAD", "/api/integrations/glab/facilities").status == 403);
	CHECK(service.request("GET", "/api/integrations/glabx").status == 404);
	for (const std::string_view path : {"/facilities", "/reservations", "/meetings", "/meet/status"}) {
		const HttpAnswer answer = service.request("GET", "/api/integrations/glab" + std::string(path));
		CHECK(answer.status == 401);
		CHECK(answer.body == R"({"error":"scoped_delegation_required"})");
		CHECK(answer.headers.get("cache-control") == "private, no-store");
	}
}

AEDILIS_TEST(http_glab_bodies_are_limited_by_operation) {
	const ServiceUnderTest service;
	const std::string proof = "Authorization: Cernere-Delegation " + std::string(43, 'd')
		+ "\r\nX-Cernere-Request-Id: one\r\nX-Glab-Booking-Context: signed\r\nContent-Type: application/json\r\n";
	const std::string id = "/0f8fad5b-d9cb-469f-a165-70867728950e";
	const auto send = [&](std::string_view method, const std::string& path, std::string_view length) {
		return service.request(method, "/api/integrations/glab" + path,
			proof + "Content-Length: " + std::string(length) + "\r\n");
	};
	const HttpAnswer large = send("POST", "/reservations", "65537");
	CHECK(large.status == 413);
	CHECK(large.body == R"({"error":"delegated_request_ended_or_invalid"})");
	CHECK(large.headers.get("cache-control") == "private, no-store");
	CHECK(send("DELETE", "/meetings" + id, "65537").status == 413);
	CHECK(send("DELETE", "/reservations" + id, "1").status == 413);
	CHECK(send("POST", "/meet" + id, "8193").status == 413);
	// Without a delegation the size does not matter.
	CHECK(service.request("POST", "/api/integrations/glab/reservations", "Content-Length: 65537\r\n").status == 401);
	const HttpAnswer unconfirmed = send("DELETE", "/reservations" + id, "0");
	CHECK(unconfirmed.status == 503);
	CHECK(unconfirmed.body == R"({"error":"current_delegation_unconfirmed"})");
}

// test/meeting-create-route.test.ts: a slash at the end is another path.
AEDILIS_TEST(http_meeting_paths_are_exact_and_not_cached) {
	const ServiceUnderTest service;
	CHECK(service.request("GET", "/api/meetings/config").status == 200);
	for (const std::string_view path : {"/api/meetings/", "/api/meetings/one/unknown"}) {
		const HttpAnswer answer = service.request("GET", path);
		CHECK(answer.status == 404);
		CHECK(answer.body == R"({"error":"not_found"})");
		CHECK(answer.headers.get("cache-control") == "no-store");
	}
	CHECK(service.request("GET", "/api/meetingsx").headers.count("cache-control") == 0);
}

AEDILIS_TEST(http_meeting_changes_are_checked_and_limited_to_128_kib) {
	const ServiceUnderTest service;
	constexpr std::string_view kPage = "Origin: https://ae.example\r\nContent-Type: application/json\r\n";
	const HttpAnswer started =
		service.request("POST", "/api/meetings/session/login/start", std::string(kPage) + "Content-Length: 2\r\n", "{}");
	CHECK(started.status == 200);
	CHECK(started.headers.get("set-cookie").starts_with("__Host-aedilis_login_nonce="));
	CHECK(service.request("POST", "/api/meetings/session/login/start", "Content-Length: 2\r\n", "{}").status == 403);
	const HttpAnswer large =
		service.request("POST", "/api/meetings", std::string(kPage) + "Content-Length: 131073\r\n");
	CHECK(large.status == 413);
	CHECK(large.headers.get("content-type") == "application/json");
	CHECK(large.body == R"({"error":"入力が大きすぎます"})");
}

AEDILIS_TEST(http_managed_meet_paths_are_exact_and_not_cached) {
	const ServiceUnderTest service;
	const HttpAnswer status = service.request("GET", "/api/meet/status");
	CHECK(status.status == 401);
	CHECK(status.headers.get("cache-control") == "no-store");
	CHECK(status.headers.get("referrer-policy") == "no-referrer");
	for (const std::string_view path : {"/api/meet/", "/api/meet/one/unknown", "/api/meet/oauth/unknown"}) {
		const HttpAnswer answer = service.request("GET", path);
		CHECK(answer.status == 404);
		CHECK(answer.body == R"({"error":"not_found"})");
		CHECK(answer.headers.get("cache-control") == "no-store");
	}
	CHECK(service.request("GET", "/api/meetx").headers.count("cache-control") == 0);
}

AEDILIS_TEST(http_managed_meet_bodies_are_limited_to_8_kib) {
	const ServiceUnderTest service;
	constexpr std::string_view kPage = "Origin: https://ae.example\r\nContent-Type: application/json\r\n";
	const HttpAnswer large =
		service.request("POST", "/api/meet/oauth/start", std::string(kPage) + "Content-Length: 8193\r\n");
	CHECK(large.status == 503);
	CHECK(large.body == R"({"error":"Meet連携に失敗しました。再読込してください"})");
}

// test/meeting-pages.test.ts
AEDILIS_TEST(http_meeting_pages_have_one_address) {
	const ServiceUnderTest service;
	const std::string id = "7395f8d0-a6b6-4c44-808b-24e3073dc777";
	const HttpAnswer page = service.request("GET", "/meeting/" + id);
	CHECK(page.status == 200);
	CHECK(page.body == "content of meetings.html");
	CHECK(page.headers.get("referrer-policy") == "no-referrer");
	CHECK(page.headers.get("x-frame-options") == "DENY");
	CHECK(service.request("GET", "/meetings").body == "content of meetings.html");
	for (const std::string& older :
		{"/meetings?meeting=" + id, "/meetings.html?meeting=" + id, "/meetings/?meeting=" + id, "/meeting/" + id + "/"}) {
		const HttpAnswer answer = service.request("GET", older);
		CHECK(answer.status == 308);
		CHECK(answer.headers.get("location") == "/meeting/" + id);
	}
	CHECK(service.request("GET", "/meetings.html").headers.get("location") == "/meetings");
	for (const std::string_view path : {"/meeting/not-an-id", "/meetings?meeting=https://example.com"}) {
		const HttpAnswer answer = service.request("GET", path);
		CHECK(answer.status == 404);
		CHECK(answer.body == "会議URLが不正です");
	}
}

AEDILIS_TEST(http_meeting_assets_are_never_stored) {
	const ServiceUnderTest service;
	for (const std::string_view path : {"/meetings.js?v=1", "/meetings.css?v=1", "/meetings-controls.css?v=1"}) {
		const HttpAnswer answer = service.request("GET", path);
		CHECK(answer.status == 200);
		CHECK(answer.headers.get("cache-control") == "no-store");
	}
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
