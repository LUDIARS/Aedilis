// GET /api/health bodies and the database probe (runtime.md §2.4).
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "persistence/database.hpp"
#include "persistence/value_codec.hpp"
#include "runtime/health_body.hpp"
#include "runtime/health_route.hpp"
#include "support/fake_database.hpp"
#include "support/test.hpp"

namespace {

aedilis::runtime::HealthFacts facts() {
	return {"0.2.0", 17502, std::nullopt};
}

portus::Reply call(std::shared_ptr<portus::DbPool> pool) {
	const portus::RouteDef route = aedilis::runtime::health_route(facts(),
		std::make_shared<aedilis::persistence::Database>(std::move(pool)));
	portus::RequestContext request;
	return route.handler(request);
}

}

AEDILIS_TEST(health_ok_body_keeps_key_order) {
	CHECK(aedilis::runtime::health_ok_body(facts()).dump()
		== R"({"ok":true,"service":"aedilis","version":"0.2.0","port":17502,"databaseBackend":"postgres","defaultGatewayUrl":null})");
	auto with_gateway = facts();
	with_gateway.default_gateway_url = "http://192.168.0.2:8443";
	CHECK(aedilis::runtime::health_ok_body(with_gateway).at("defaultGatewayUrl").as_string() == "http://192.168.0.2:8443");
}

AEDILIS_TEST(health_answers_200_when_the_database_answers) {
	const auto pool = std::make_shared<aedilis::testing::FakePool>(
		[](const portus::DbQuery&, portus::DbResult& result) {
			aedilis::testing::answer(result, {{"healthy", aedilis::persistence::kOidInt4}}, {{"1"}});
		});
	const auto reply = call(pool);
	CHECK(pool->log() == std::vector<std::string>({"ACQUIRE", "SELECT 1 AS healthy", "RELEASE"}));
	CHECK(reply.status == 200);
	CHECK(reply.body == aedilis::runtime::health_ok_body(facts()).dump());
}

AEDILIS_TEST(health_answers_503_without_details_when_the_database_fails) {
	constexpr std::string_view unavailable =
		R"({"ok":false,"service":"aedilis","version":"0.2.0","databaseBackend":"postgres"})";
	const auto failing = call(std::make_shared<aedilis::testing::FakePool>(
		[](const portus::DbQuery&, portus::DbResult&) { throw portus::DbTimeout("private detail"); }));
	CHECK(failing.status == 503);
	CHECK(failing.body == unavailable);
}
