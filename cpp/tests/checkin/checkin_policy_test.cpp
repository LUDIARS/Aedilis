// The settings of a site (checkin.md §6, §7.5).
#include "checkin/checkin_policy.hpp"

#include <optional>

#include "support/test.hpp"

namespace {

using aedilis::checkin::Assurance;
using aedilis::checkin::CheckinPolicy;
using aedilis::checkin::read_checkin_policy;

}

AEDILIS_TEST(checkin_policy_has_defaults) {
	CHECK(read_checkin_policy(std::nullopt, std::nullopt) == (CheckinPolicy{Assurance::Medium, 5}));
	CHECK(read_checkin_policy("", "") == CheckinPolicy());
	CHECK(read_checkin_policy("HIGH", "often") == CheckinPolicy());
}

AEDILIS_TEST(checkin_policy_reads_the_least_assurance) {
	CHECK(read_checkin_policy("low", std::nullopt).min_assurance == Assurance::Low);
	CHECK(read_checkin_policy(" high\n", std::nullopt).min_assurance == Assurance::High);
	CHECK(read_checkin_policy("manual", std::nullopt).min_assurance == Assurance::Manual);
}

AEDILIS_TEST(checkin_policy_reads_days_like_javascript) {
	const auto days = [](const char* text) { return read_checkin_policy(std::nullopt, text).passkey_streak_warning; };
	CHECK(days(" 7 ") == 7);
	CHECK(days("1e1") == 10);
	CHECK(days("0x10") == 16);
	CHECK(days("7.0") == 7);
	for (const char* const unusable : {"0", "-1", "1.5", "Infinity", " "}) CHECK(days(unusable) == 5);
	CHECK(days("1e300") == 9'007'199'254'740'991);
}
