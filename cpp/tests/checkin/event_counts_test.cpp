// The counts a gateway reports (checkin.md §2.5, §9.7).
#include "checkin/event_counts.hpp"

#include <string>

#include "support/checkin_tables.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::checkin;
using portus::Json;

}

AEDILIS_TEST(event_counts_are_whole_and_not_negative) {
	for (const char* const accepted : {"{}", R"({"face_verified":4,"retry":0})", R"({"a":-0})", R"({"a":1e3})",
			R"({"a":9007199254740991})"}) {
		CHECK(is_event_counts(Json::parse(accepted)));
	}
	for (const char* const refused : {"null", "[]", "[1]", "1", R"("text")", R"({"a":1.5})", R"({"a":-1})",
			R"({"a":"1"})", R"({"a":null})", R"({"a":1e400})", R"({"a":9007199254740992})"}) {
		CHECK(!is_event_counts(Json::parse(refused)));
	}
}

AEDILIS_TEST(event_counts_are_stored_as_json_stringify_writes_them) {
	aedilis::testing::CheckinTables tables;
	const std::string id =
		insert_event_counts(tables, "lan-1", Json::parse(R"({"b":1,"2":3,"a":4,"zero":-0})"), 5000);
	CHECK(tables.rows.event_summaries.size() == 1);
	CHECK(tables.rows.event_summaries.front() == (aedilis::testing::StoredColumns{{"id", id}, {"lan_id", "lan-1"},
		{"counts_json", R"({"2":3,"b":1,"a":4,"zero":0})"}, {"received_at", "5000"}}));
}
