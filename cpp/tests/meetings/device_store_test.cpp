// Which identity a device cookie stands for (test/meetings.test.ts; meetings-session.md §9.6, §9.4).
#include "meetings/device_store.hpp"

#include <string>

#include "meetings/device_credential.hpp"
#include "support/meeting_tables.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using aedilis::meetings::find_device_identity;
using Cookie = std::optional<std::string>;

class DeviceUnderTest {
public:
	DeviceUnderTest() {
		tables.rows.identities = {{.id = "participant"}};
		cookie = aedilis::meetings::add_device(tables, "participant", std::chrono::seconds(10), 0);
	}

	MeetingTables tables;
	std::string cookie;
};

}

AEDILIS_TEST(a_device_stands_for_its_identity_until_it_expires) {
	DeviceUnderTest device;
	const auto identity = find_device_identity(device.tables, device.cookie, {}, 9'999);
	CHECK(identity.has_value());
	CHECK(identity && identity->id == "participant");
	CHECK(!find_device_identity(device.tables, device.cookie, {}, 10'000));
	CHECK(!find_device_identity(device.tables, {}, {}, 0));
}

AEDILIS_TEST(a_device_needs_its_secret) {
	DeviceUnderTest device;
	const std::string id = device.tables.rows.devices.front().id;
	CHECK(!find_device_identity(device.tables, id + "." + std::string(43, 'x'), {}, 0));
	CHECK(!find_device_identity(device.tables, id, {}, 0));
}

AEDILIS_TEST(a_discord_device_counts_for_its_meeting_only) {
	DeviceUnderTest device;
	device.tables.rows.respondents.push_back({.meeting_id = "one", .owner_id = "participant", .member = {}});
	CHECK(find_device_identity(device.tables, device.cookie, "one", 0).has_value());
	CHECK(!find_device_identity(device.tables, device.cookie, "another", 0));
	CHECK(!find_device_identity(device.tables, device.cookie, {}, 0));
}

AEDILIS_TEST(expired_devices_are_removed) {
	DeviceUnderTest device;
	const std::string next = aedilis::meetings::add_device(device.tables, "participant", std::chrono::seconds(10), 10'000);
	CHECK(device.tables.rows.devices.size() == 1);
	aedilis::meetings::remove_device(device.tables, "no credential");
	CHECK(device.tables.rows.devices.size() == 1);
	aedilis::meetings::remove_device(device.tables, next);
	CHECK(device.tables.rows.devices.empty());
}
