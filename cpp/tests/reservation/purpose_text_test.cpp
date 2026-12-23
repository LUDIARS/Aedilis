// The stored form of a changed purpose (reservation.md §7 P9).
#include "reservation/purpose_text.hpp"

#include <limits>

#include "support/test.hpp"

namespace {

std::optional<std::string> changed(std::string_view json) {
	return aedilis::reservation::changed_purpose(portus::Json::parse(json));
}

}

AEDILIS_TEST(purpose_that_is_null_is_kept) {
	CHECK(!changed("null"));
	CHECK(changed(R"("")") == "");
	CHECK(changed(R"("定例 \"A\"")") == R"(定例 "A")");
}

AEDILIS_TEST(purpose_of_another_type_gets_javascripts_text) {
	CHECK(changed("5") == "5");
	CHECK(changed("1e21") == "1e+21");
	CHECK(changed("0.1") == "0.1");
	CHECK(changed("-0") == "0");
	CHECK(changed("true") == "true");
	CHECK(changed("false") == "false");
	CHECK(changed(R"({ "b": 1, "a": [null, "x"] })") == R"({"b":1,"a":[null,"x"]})");
	CHECK(aedilis::reservation::changed_purpose(-std::numeric_limits<double>::infinity()) == "-Infinity");
}

AEDILIS_TEST(purpose_array_becomes_a_postgres_array_literal) {
	CHECK(changed(R"([1,"a",null,[true]])") == R"({"1","a",NULL,{"true"}})");
	CHECK(changed("[]") == "{}");
	CHECK(changed(R"(["a\\b","c\"d",{"k":"v"}])") == R"({"a\\b","c\"d","{\"k\":\"v\"}"})");
}
