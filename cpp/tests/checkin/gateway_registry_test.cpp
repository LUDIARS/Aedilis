// The registered gateways (test/checkin.test.ts, checkin.md §9.1).
#include "checkin/gateway_registry.hpp"

#include <vector>

#include "support/checkin_tables.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::checkin;

const Gateway kFirst{"lan-1", "PEM1", "room-101", "Room 101", "hash-1", 10};

}

AEDILIS_TEST(gateway_is_stored_and_found) {
	aedilis::testing::CheckinTables tables;
	CHECK(save_gateway(tables, kFirst) == kFirst);
	CHECK(find_gateway(tables, "lan-1") == kFirst);
	CHECK(find_gateway_by_token_hash(tables, "hash-1") == kFirst);
	CHECK(!find_gateway(tables, "no-such-lan"));
	CHECK(!find_gateway_by_token_hash(tables, "hash-2"));
}

AEDILIS_TEST(gateway_registered_again_keeps_only_its_first_time) {
	aedilis::testing::CheckinTables tables;
	static_cast<void>(save_gateway(tables, kFirst));
	const Gateway replaced{"lan-1", "PEM2", "room-2", "", "replacement-token-hash", 10};
	CHECK(save_gateway(tables, {"lan-1", "PEM2", "room-2", "", "replacement-token-hash", 99}) == replaced);
	CHECK(list_gateways(tables) == (std::vector{replaced}));
	CHECK(!find_gateway_by_token_hash(tables, "hash-1"));
}

AEDILIS_TEST(gateways_are_listed_from_the_oldest) {
	aedilis::testing::CheckinTables tables;
	const Gateway older{"lan-2", "PEM", "room-2", "", "", 5};
	static_cast<void>(save_gateway(tables, kFirst));
	static_cast<void>(save_gateway(tables, older));
	CHECK(list_gateways(tables) == (std::vector{older, kFirst}));
}
