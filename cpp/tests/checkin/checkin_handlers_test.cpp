// The routes that record something (test/checkin-gateway-routes.test.ts, test/gps-checkin-route.test.ts, checkin.md
// §9.2, §9.5). The login itself is tested with auth/authenticated_route.hpp.
#include "checkin/checkin_handlers.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "checkin/gateway_auth.hpp"
#include "portus/util.hpp"
#include "support/checkin_fixture.hpp"
#include "support/multipart_form.hpp"
#include "support/photo_builder.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using namespace aedilis::checkin;
using portus::Json;

portus::RequestContext json_request(const Json& body, std::string_view token = {}) {
	portus::RequestContext ctx;
	ctx.method = "POST";
	ctx.headers.add("content-type", "application/json");
	if (!token.empty()) ctx.headers.add("authorization", "Bearer " + std::string(token));
	ctx.body = body.dump();
	return ctx;
}

aedilis::auth::AuthIdentity person(std::string user_id) {
	aedilis::auth::AuthIdentity caller;
	caller.user_id = std::move(user_id);
	return caller;
}

portus::Reply verify(const CheckinFixture& fixture, const Json& body, std::string user_id = "user-alice") {
	portus::RequestContext ctx = json_request(body);
	return post_attestation(fixture.services)(ctx, person(std::move(user_id)));
}

Json attestation_body(const CheckinFixture& fixture, const Json& claims) {
	return Json::object({{"attestation", fixture.gateway.sign(claims)}});
}

portus::Reply verify_by_gateway(const CheckinFixture& fixture, const Json& claims, std::string_view token = kGatewayToken) {
	portus::RequestContext ctx = json_request(attestation_body(fixture, claims), token);
	return require_gateway(fixture.tables, post_gateway_attestation(fixture.services))(ctx);
}

portus::Reply report_counts(const CheckinFixture& fixture, const Json& body) {
	portus::RequestContext ctx = json_request(body, kGatewayToken);
	return require_gateway(fixture.tables, post_event_counts(fixture.tables))(ctx);
}

// A valid form at the place of the gateway, with a photo taken now.
std::string gps_form(const CheckinFixture& fixture, const std::string& photo, std::string_view lat = "35.5") {
	const std::int64_t now = portus::now_ms();
	const Json statement = Json::object({{"lanId", "lan-1"}, {"facilityId", "room-101"}, {"lat", 35.5}, {"lon", 139.5},
		{"radiusM", 50}, {"issuedAt", now}, {"purpose", "location"}});
	return MultipartForm().field("locationStatement", fixture.gateway.sign(statement)).field("lat", lat)
		.field("lon", "139.5").field("accuracyM", "12").field("positionAt", std::to_string(now))
		.file("photo", "image/jpeg", photo).body();
}

std::string photo_taken_now() {
	return build_jpeg(ExifSpec{exif_date_time(portus::now_ms()), "", std::nullopt});
}

portus::Reply check_in_by_gps(const CheckinFixture& fixture, std::string form, std::string user_id) {
	portus::RequestContext ctx;
	ctx.method = "POST";
	ctx.headers.add("content-type", kMultipartType);
	ctx.body = std::move(form);
	return post_gps_checkin(fixture.services)(ctx, person(std::move(user_id)));
}

bool is_answer(const portus::Reply& reply, int status, std::string_view body) {
	return reply.status == status && reply.body == body;
}

}

AEDILIS_TEST(verify_answers_the_attendance) {
	CheckinFixture fixture;
	const std::int64_t now = portus::now_ms();
	fixture.reserve("booking", {now - 60'000, now + 60'000});
	const portus::Reply reply = verify(fixture, attestation_body(fixture, attestation_claims(now)));
	CHECK(fixture.tables->rows.attendance.size() == 1);
	if (fixture.tables->rows.attendance.empty()) return;
	CHECK(is_answer(reply, 200, R"({"ok":true,"attendanceId":")" + fixture.tables->rows.attendance.front().id
		+ R"(","matchedReservation":"booking"})"));
}

AEDILIS_TEST(verify_needs_an_attestation) {
	const CheckinFixture fixture;
	constexpr std::string_view kRequired = R"({"error":"bad_request","code":"ATTESTATION_REQUIRED"})";
	for (const Json& body : {Json::object(), Json(), Json::array(), Json::object({{"attestation", ""}}),
			Json::object({{"attestation", 1}})}) {
		CHECK(is_answer(verify(fixture, body), 400, kRequired));
	}
	portus::RequestContext broken;
	broken.body = "{";
	CHECK(is_answer(post_attestation(fixture.services)(broken, person("user-alice")), 400, kRequired));
}

AEDILIS_TEST(verify_answers_why_it_refuses) {
	const CheckinFixture fixture;
	const std::int64_t now = portus::now_ms();
	const Json body = attestation_body(fixture, attestation_claims(now));
	CHECK(is_answer(verify(fixture, body, "user-bob"), 403, R"({"error":"subject_mismatch","code":"SUBJECT_MISMATCH"})"));
	CHECK(verify(fixture, body).status == 200);
	CHECK(is_answer(verify(fixture, body), 409, R"({"error":"replay_detected","code":"REPLAY_DETECTED"})"));
	CHECK(is_answer(verify(fixture, Json::object({{"attestation", "not-a-valid-token"}})), 400,
		R"({"error":"attestation_malformed","code":"ATTESTATION_MALFORMED"})"));
}

AEDILIS_TEST(gateway_routes_need_a_registered_token) {
	const CheckinFixture fixture;
	const Json claims = attestation_claims(portus::now_ms());
	const std::string unknown(43, 'x');
	for (const std::string_view token : {std::string_view(), std::string_view(unknown)}) {
		CHECK(is_answer(verify_by_gateway(fixture, claims, token), 401,
			R"({"error":"unauthorized","code":"GATEWAY_TOKEN_REQUIRED"})"));
	}
	CHECK(fixture.tables->rows.attendance.empty());
	// A gateway that was registered before there were tokens cannot call.
	fixture.tables->rows.gateways.front().token_hash.clear();
	CHECK(verify_by_gateway(fixture, claims).status == 401);
}

AEDILIS_TEST(gateway_checks_people_in) {
	const CheckinFixture fixture;
	Json claims = attestation_claims(portus::now_ms());
	claims.set("purpose", "mfa");
	CHECK(is_answer(verify_by_gateway(fixture, claims), 403, R"({"error":"purpose_mismatch","code":"PURPOSE_MISMATCH"})"));
	claims.set("purpose", "attendance");
	CHECK(verify_by_gateway(fixture, claims).status == 200);
}

AEDILIS_TEST(gateway_reports_event_counts) {
	const CheckinFixture fixture;
	const portus::Reply reply =
		report_counts(fixture, Json::object({{"counts", Json::object({{"face_verified", 4}, {"retry", 1}})}}));
	CHECK(fixture.tables->rows.event_summaries.size() == 1);
	if (fixture.tables->rows.event_summaries.empty()) return;
	const StoredColumns& stored = fixture.tables->rows.event_summaries.front();
	CHECK(is_answer(reply, 200, R"({"ok":true,"summaryId":")" + stored.at("id") + R"("})"));
	CHECK(stored.at("lan_id") == "lan-1");
	CHECK(stored.at("counts_json") == R"({"face_verified":4,"retry":1})");
	for (const Json& body : {Json::object(), Json(), Json::object({{"counts", Json::object({{"a", -1}})}})}) {
		CHECK(is_answer(report_counts(fixture, body), 400, R"({"error":"bad_request","code":"COUNTS_REQUIRED"})"));
	}
}

AEDILIS_TEST(gps_route_records_an_attendance) {
	const CheckinFixture fixture;
	const std::string photo = photo_taken_now();
	const portus::Reply reply = check_in_by_gps(fixture, gps_form(fixture, photo), "student-1");
	CHECK(fixture.tables->rows.attendance.size() == 1);
	if (fixture.tables->rows.attendance.empty()) return;
	const StoredAttendance& stored = fixture.tables->rows.attendance.front();
	CHECK(is_answer(reply, 200, R"({"ok":true,"attendanceId":")" + stored.id + R"("})"));
	CHECK(stored.record.user_id == "student-1");
	CHECK(stored.record.method == CheckinMethod::Gps);
	CHECK(is_answer(check_in_by_gps(fixture, gps_form(fixture, photo), "student-2"), 409, R"({"error":"photo_reused"})"));
}

AEDILIS_TEST(gps_route_answers_why_it_refuses) {
	const CheckinFixture fixture;
	const std::string photo = photo_taken_now();
	CHECK(is_answer(check_in_by_gps(fixture, gps_form(fixture, photo, "91"), "student-1"), 400,
		R"({"error":"invalid_input"})"));
	CHECK(is_answer(check_in_by_gps(fixture, "", "student-1"), 400, R"({"error":"invalid_input"})"));
	CHECK(check_in_by_gps(fixture, gps_form(fixture, "not a jpeg"), "student-1").body == R"({"error":"photo_invalid"})");
	CHECK(fixture.tables->rows.attendance.empty());
}
