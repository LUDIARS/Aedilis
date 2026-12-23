// Registering gateways (checkin.md §2.8, §2.9).
#include "checkin/gateway_admin.hpp"

#include <string>
#include <string_view>
#include <utility>

#include "checkin/gateway_token.hpp"
#include "support/checkin_fixture.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using aedilis::checkin::Gateway;
using portus::Json;

portus::Reply register_with(const CheckinFixture& fixture, const std::string& body) {
	portus::RequestContext ctx;
	ctx.method = "POST";
	ctx.body = body;
	return aedilis::checkin::post_gateway(fixture.tables)(ctx, {});
}

Json new_gateway(const std::string& public_key_pem) {
	return Json::object({{"lanId", "lan-2"}, {"publicKeyPem", public_key_pem}, {"facilityId", "room-202"}});
}

}

AEDILIS_TEST(gateway_is_registered_with_a_new_token) {
	const CheckinFixture fixture;
	const std::string pem = GatewaySigner().public_key_pem();
	const portus::Reply reply = register_with(fixture, new_gateway(pem).dump());
	CHECK(reply.status == 200);
	CHECK(fixture.tables->rows.gateways.size() == 2);
	if (reply.status != 200 || fixture.tables->rows.gateways.size() != 2) return;
	const Gateway& stored = fixture.tables->rows.gateways.back();
	const Json answer = Json::parse(reply.body);
	const std::string token = answer.at("gatewayToken").as_string();
	CHECK(token.size() == 43);
	CHECK(stored.token_hash == aedilis::checkin::hash_gateway_token(token));
	CHECK(stored.public_key_pem == pem);
	CHECK(answer.at("gateway") == Json::object({{"lan_id", "lan-2"}, {"public_key_pem", pem},
		{"facility_id", "room-202"}, {"label", ""}, {"created_at", stored.created_at}}));
	CHECK(!reply.body.contains(stored.token_hash));
}

AEDILIS_TEST(gateway_registered_again_gets_another_token) {
	const CheckinFixture fixture;
	Json gateway = new_gateway(GatewaySigner().public_key_pem());
	gateway.set("lanId", "lan-1");
	gateway.set("label", "New");
	CHECK(register_with(fixture, gateway.dump()).status == 200);
	CHECK(fixture.tables->rows.gateways.size() == 1);
	const Gateway& stored = fixture.tables->rows.gateways.front();
	CHECK(stored.label == "New");
	CHECK(stored.created_at == 1);
	CHECK(stored.token_hash != aedilis::checkin::hash_gateway_token(kGatewayToken));
}

AEDILIS_TEST(gateway_registration_is_checked) {
	const CheckinFixture fixture;
	CHECK(register_with(fixture, "{").body == R"({"error":"bad_json"})");
	CHECK(register_with(fixture, "null").status == 400);
	constexpr std::string_view kRequired =
		R"({"error":"bad_request","code":"lanId/publicKeyPem/facilityId required"})";
	for (const char* const name : {"lanId", "publicKeyPem", "facilityId"}) {
		for (const Json& value : {Json(), Json(""), Json(1)}) {
			Json gateway = new_gateway(GatewaySigner().public_key_pem());
			gateway.set(name, value);
			const portus::Reply reply = register_with(fixture, gateway.dump());
			CHECK(reply.status == 400);
			CHECK(reply.body == kRequired);
		}
	}
	for (const std::string& pem : {std::string("PEM2"), new_rsa_public_pem()}) {
		const portus::Reply reply = register_with(fixture, new_gateway(pem).dump());
		CHECK(reply.status == 400);
		CHECK(reply.body == R"({"error":"bad_request","code":"INVALID_PUBLIC_KEY"})");
	}
	CHECK(fixture.tables->rows.gateways.size() == 1);
}

AEDILIS_TEST(gateways_are_listed_without_their_hashes) {
	const CheckinFixture fixture;
	portus::RequestContext ctx;
	const portus::Reply reply = aedilis::checkin::get_gateways(fixture.tables)(ctx, {});
	CHECK(reply.status == 200);
	CHECK(Json::parse(reply.body) == Json::object({{"items", Json::array({Json::object({{"lan_id", "lan-1"},
		{"public_key_pem", fixture.gateway.public_key_pem()}, {"facility_id", "room-101"}, {"label", "Room 101"},
		{"created_at", 1}})})}}));
}
