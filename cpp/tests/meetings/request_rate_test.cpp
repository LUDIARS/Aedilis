// How often one address may change something (meetings-session.md §7.10).
#include "meetings/request_rate.hpp"

#include <string>

#include "support/refusal.hpp"
#include "support/test.hpp"

using namespace aedilis::meetings;
using aedilis::testing::refusal_of;

AEDILIS_TEST(an_address_makes_120_changes_a_minute) {
	RequestRate rate;
	for (int i = 0; i < kMaxChangesPerWindow; ++i) rate.count("one", 1000 + i);
	CHECK(refusal_of([&] { rate.count("one", 1200); }) == "429 操作が多すぎます。1分後にお試しください");
	CHECK(refusal_of([&] { rate.count("another", 1200); }).empty());
	CHECK(!refusal_of([&] { rate.count("one", 1000 + kRateWindowMs - 1); }).empty());
	// The minute starts with the first change.
	CHECK(refusal_of([&] { rate.count("one", 1000 + kRateWindowMs); }).empty());
}

AEDILIS_TEST(the_number_of_counted_addresses_is_limited) {
	RequestRate rate;
	for (std::size_t i = 0; i < kMaxRatedAddresses; ++i) rate.count(std::to_string(i), 0);
	CHECK(refusal_of([&] { rate.count("one more", 1); }) == "429 時間をおいて再度お試しください");
	CHECK(refusal_of([&] { rate.count("0", 1); }).empty());
	CHECK(refusal_of([&] { rate.count("one more", kRateWindowMs); }).empty());
}
