// Loading the master file (test/facility-source.test.ts). A broken file never stops the start.
#include "facility/local_facility_source.hpp"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "support/memory_log_sink.hpp"
#include "support/temporary_directory.hpp"
#include "support/test.hpp"

namespace {

using aedilis::facility::Facility;
using aedilis::facility::LocalFacilitySource;

struct Loaded {
	LocalFacilitySource source;
	portus::LogRecord record;
};

Loaded load(const std::filesystem::path& path) {
	const auto sink = std::make_shared<aedilis::testing::MemoryLogSink>();
	LocalFacilitySource source =
		aedilis::facility::load_local_facilities(path, portus::Logger("app", portus::LogLevel::Info, {sink}));
	const std::vector<portus::LogRecord> records = sink->records();
	CHECK(records.size() == 1);
	return {std::move(source), records.empty() ? portus::LogRecord() : records.front()};
}

Loaded load_text(std::string_view content) {
	const aedilis::testing::TemporaryDirectory directory;
	directory.write("facilities.json", content);
	return load(directory.path() / "facilities.json");
}

}

AEDILIS_TEST(facility_file_is_loaded) {
	const Loaded loaded = load_text(R"([{"id":"room-a","name":"Room A","location":"2F","capacity":10,)"
		R"("equipment":["projector","wifi"]},{"id":"room-b","name":"Room B"}])");
	CHECK(loaded.source.source_name() == "local");
	CHECK(loaded.source.list().size() == 2);
	const auto room = loaded.source.find("room-a");
	CHECK(room && room->name == "Room A" && room->location == "2F" && room->capacity == 10);
	CHECK(room && room->equipment == std::vector<std::string>({"projector", "wifi"}));
	CHECK(!loaded.source.find("ROOM-A"));
	CHECK(!loaded.source.find("missing"));
	CHECK(loaded.record.level == portus::LogLevel::Info);
	CHECK(loaded.record.msg.starts_with("[facility] LocalFacilitySource: 2 件 ("));
}

AEDILIS_TEST(facility_file_that_cannot_be_used_gives_an_empty_master) {
	const aedilis::testing::TemporaryDirectory directory;
	const Loaded missing = load(directory.path() / "missing.json");
	CHECK(missing.source.list().empty());
	CHECK(missing.record.level == portus::LogLevel::Warn);
	CHECK(missing.record.msg.ends_with("— 空で起動"));
	for (const std::string& content : {std::string("not json"), std::string(),
			std::string("\xEF\xBB\xBF[{\"id\":\"a\",\"name\":\"A\"}]"), std::string(1024 * 1024 + 1, ' ')}) {
		const Loaded broken = load_text(content);
		CHECK(broken.source.list().empty());
		CHECK(broken.record.level == portus::LogLevel::Warn);
	}
}

AEDILIS_TEST(facility_file_without_a_list_is_empty_without_a_warning) {
	const Loaded loaded = load_text("{}");
	CHECK(loaded.source.list().empty());
	CHECK(loaded.record.level == portus::LogLevel::Info);
}

// new Map(entries): the last value at the first place.
AEDILIS_TEST(facility_with_a_repeated_id_keeps_its_place) {
	const Loaded loaded =
		load_text(R"([{"id":"a","name":"first"},{"id":"b","name":"B"},{"id":"a","name":"last"}])");
	const std::vector<Facility> facilities = loaded.source.list();
	CHECK(facilities.size() == 2);
	CHECK(facilities.at(0).name == "last" && facilities.at(1).name == "B");
	CHECK(loaded.source.find("a")->name == "last");
	// Node counts before it drops the repeated one.
	CHECK(loaded.record.msg.contains(" 3 件 "));
}
