// Request bodies as Hono's c.req.json().catch(() => null) and the truth test after it see them.
#include "http/request_body.hpp"

#include <limits>
#include <string>

#include "support/test.hpp"

namespace {

using aedilis::http::is_truthy;
using portus::Json;

std::optional<Json> read(std::string body) {
	portus::RequestContext ctx;
	ctx.body = std::move(body);
	return aedilis::http::truthy_json_body(ctx);
}

}

AEDILIS_TEST(truth_of_json_values_is_javascripts) {
	for (const Json& value : {Json(), Json(false), Json(0), Json(-0.0), Json("")}) CHECK(!is_truthy(value));
	for (const Json& value : {Json(true), Json(1), Json(std::numeric_limits<double>::infinity()), Json("0"),
			Json::array(), Json::object()}) {
		CHECK(is_truthy(value));
	}
}

AEDILIS_TEST(body_that_is_not_json_or_not_truthy_is_missing) {
	for (const char* const body : {"", "{", "{} x", "null", "false", "0", "\"\""}) CHECK(!read(body));
	CHECK(read("{}") == Json::object());
	CHECK(read("5") == Json(5));
	CHECK(read(" [1] ") == Json::array({1}));
}

AEDILIS_TEST(body_is_decoded_like_request_text) {
	CHECK(read("\xEF\xBB\xBF{\"a\":1}") == Json::object({{"a", 1}}));
	CHECK(read("{\"a\":\"\xFF\"}") == Json::object({{"a", "\xEF\xBF\xBD"}}));
}

AEDILIS_TEST(body_nested_too_deeply_is_missing) {
	CHECK(read(std::string(60, '[') + std::string(60, ']')));
	CHECK(!read(std::string(80, '[') + std::string(80, ']')));
}
