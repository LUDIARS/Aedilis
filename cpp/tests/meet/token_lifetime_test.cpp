// How long a token lives (meet.md §7.8).
#include "meet/token_lifetime.hpp"

#include <limits>
#include <stdexcept>

#include "support/test.hpp"

using namespace aedilis::meet;
using portus::Json;

AEDILIS_TEST(a_lifetime_is_a_positive_number) {
	const auto lifetime = [](Json expires_in) {
		return read_lifetime(Json::object({{"expires_in", std::move(expires_in)}}));
	};
	CHECK(lifetime(3599) == 3599.0);
	CHECK(lifetime(0.5) == 0.5);
	for (const Json& value : {Json(), Json("3599"), Json(0), Json(-1), Json(std::numeric_limits<double>::infinity())}) {
		CHECK(!lifetime(value));
	}
	CHECK(!read_lifetime(Json()));
}

AEDILIS_TEST(an_expiry_is_a_javascript_date) {
	CHECK(expiry_time(1'800'000'000'000, 3599) == "2027-01-15T08:59:59.000Z");
	CHECK(expiry_time(0, 0.0015) == "1970-01-01T00:00:00.001Z");
	CHECK_THROWS_MESSAGE(expiry_time(0, 8.64e12 + 1), std::out_of_range, "the token of Google lives too long");
}
