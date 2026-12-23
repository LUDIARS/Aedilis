// The limits on JSON from outside the process (auth.md §10.3).
#include "http/external_json.hpp"

#include <string_view>

#include "support/test.hpp"

namespace {

using aedilis::http::parse_external_json;

constexpr aedilis::http::JsonLimits kLimits{.max_bytes = 32, .max_values = 4, .max_depth = 2};

bool is_refused_at(std::string_view text, portus::JsonLimit limit) {
	try {
		static_cast<void>(parse_external_json(text, kLimits));
	} catch (const portus::JsonLimitError& error) {
		return error.limit() == limit;
	}
	return false;
}

}

AEDILIS_TEST(external_json_within_the_limits_is_parsed) {
	CHECK(parse_external_json(R"({"a":[1,"two"]})", kLimits).dump() == R"({"a":[1,"two"]})");
	CHECK(parse_external_json("[1,2,3]", kLimits).items().size() == 3);
}

AEDILIS_TEST(external_json_over_a_limit_is_refused) {
	CHECK(is_refused_at(R"("0123456789012345678901234567890")", portus::JsonLimit::bytes));
	CHECK(is_refused_at("[1,2,3,4]", portus::JsonLimit::values));
	CHECK(is_refused_at("[[[1]]]", portus::JsonLimit::depth));
}

AEDILIS_TEST(external_json_with_a_syntax_error_is_refused) {
	bool refused = false;
	try {
		static_cast<void>(parse_external_json("{", kLimits));
	} catch (const portus::JsonError&) {
		refused = true;
	}
	CHECK(refused);
}
