// Reading the members of a request body (validation.ts; meetings-core.md §7.1).
#include "meetings/body_fields.hpp"

#include <string>

#include "support/refusal.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::meetings;
using aedilis::testing::refusal_of;
using portus::Json;

portus::RequestContext request(std::string body) {
	portus::RequestContext ctx;
	ctx.body = std::move(body);
	return ctx;
}

}

AEDILIS_TEST(a_body_must_be_a_json_object) {
	CHECK(object_body(request(R"({"a":1})")).at("a").as_number() == 1);
	for (const char* const body : {"[]", "null", "1", "\"text\""}) {
		CHECK(refusal_of([body] { return object_body(request(body)); }) == "400 入力形式が不正です");
	}
	bool is_json_error = false;
	try {
		static_cast<void>(object_body(request("{")));
	} catch (const portus::JsonError&) {
		is_json_error = true;
	}
	CHECK(is_json_error);
}

AEDILIS_TEST(text_is_measured_before_it_is_trimmed) {
	CHECK(read_text("  name ", 7, TextRule::Required) == "name");
	CHECK(refusal_of([] { return read_text("  name ", 6, TextRule::Required); })
		== "400 文字数・必須項目を確認してください（最大6文字）");
	// 𠮷 is two UTF-16 units.
	CHECK(read_text("𠮷", 2, TextRule::Required) == "𠮷");
	CHECK(!refusal_of([] { return read_text("𠮷", 1, TextRule::Required); }).empty());
}

AEDILIS_TEST(only_optional_text_may_be_blank) {
	CHECK(read_text(" ", 5, TextRule::MayBeEmpty).empty());
	CHECK(!refusal_of([] { return read_text(" ", 5, TextRule::Required); }).empty());
	for (const Json& value : {Json(), Json(1), Json(true)}) {
		CHECK(!refusal_of([&value] { return read_text(value, 5, TextRule::MayBeEmpty); }).empty());
	}
}

AEDILIS_TEST(a_revision_is_a_safe_integer_from_one) {
	CHECK(read_revision(1) == 1);
	CHECK(read_revision(9007199254740991.0) == 9007199254740991);
	for (const Json& value : {Json(), Json("1"), Json(0), Json(-1), Json(1.5), Json(9007199254740992.0)}) {
		CHECK(refusal_of([&value] { return read_revision(value); }) == "400 版番号が不正です");
	}
}
