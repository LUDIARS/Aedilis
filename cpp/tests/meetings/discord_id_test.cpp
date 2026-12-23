// The IDs of Discord.
#include "meetings/discord_id.hpp"

#include <string>

#include "support/test.hpp"

using aedilis::meetings::is_discord_id;

AEDILIS_TEST(discord_ids_are_digits) {
	CHECK(is_discord_id(std::string(17, '1')));
	CHECK(is_discord_id(std::string(20, '1')));
	CHECK(!is_discord_id(std::string(16, '1')));
	CHECK(!is_discord_id(std::string(21, '1')));
	CHECK(!is_discord_id("12345678901234567x"));
	CHECK(is_discord_id("1234567890", 10, 25));
}
