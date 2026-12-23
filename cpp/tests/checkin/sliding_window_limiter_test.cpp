// The limit on attempts (checkin.md §7.10).
#include "checkin/sliding_window_limiter.hpp"

#include <string>

#include "support/test.hpp"

using aedilis::checkin::SlidingWindowLimiter;

AEDILIS_TEST(limiter_allows_a_number_of_uses_within_a_span) {
	SlidingWindowLimiter limiter(2, 1000);
	CHECK(limiter.try_consume("a", 0));
	CHECK(limiter.try_consume("a", 10));
	CHECK(!limiter.try_consume("a", 20));
	// The refused use at 20 did not count, and the one at 0 is over.
	CHECK(limiter.try_consume("a", 1001));
	CHECK(!limiter.try_consume("a", 1002));
}

AEDILIS_TEST(limiter_counts_each_key_for_itself) {
	SlidingWindowLimiter limiter(1, 1000);
	CHECK(limiter.try_consume("a", 0));
	CHECK(limiter.try_consume("b", 0));
	CHECK(!limiter.try_consume("a", 999));
	CHECK(limiter.try_consume("a", 1000));
}

AEDILIS_TEST(limiter_keeps_recent_uses_when_it_forgets_old_keys) {
	SlidingWindowLimiter limiter(1, 1000);
	CHECK(limiter.try_consume("recent", 1500));
	for (int i = 0; i < 2000; ++i) CHECK(limiter.try_consume("old " + std::to_string(i), 0));
	CHECK(limiter.try_consume("new", 2000));
	CHECK(!limiter.try_consume("recent", 2000));
	CHECK(limiter.try_consume("old 0", 2000));
}
