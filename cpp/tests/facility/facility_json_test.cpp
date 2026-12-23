// The facility master and its JSON form (reservation.md §7 P3, P4, §9.3).
#include "facility/facility_json.hpp"

#include <vector>

#include "support/test.hpp"

namespace {

using aedilis::facility::Facility;
using aedilis::facility::facility_json;
using portus::Json;

std::vector<Facility> read(std::string_view master) {
	return aedilis::facility::read_facilities(Json::parse(master));
}

}

AEDILIS_TEST(facility_master_keeps_only_entries_with_an_id_and_a_name) {
	const auto facilities = read(
		R"([{"id":"ok","name":"OK"},{"id":"no-name-here"},{"name":"no id here"},{},"not-an-object",null,[],)"
		R"({"id":1,"name":"n"},{"id":"","name":""}])");
	CHECK(facilities.size() == 2);
	CHECK(facilities.at(0).id == "ok" && facilities.at(0).name == "OK");
	CHECK(facilities.at(1) == Facility{});
}

AEDILIS_TEST(facility_master_that_is_not_an_array_is_empty) {
	for (const char* const master : {"{}", "null", "\"text\"", R"({"id":"a","name":"b"})"}) CHECK(read(master).empty());
}

AEDILIS_TEST(facility_overlap_needs_the_boolean_true) {
	const auto facilities = read(
		R"([{"id":"a","name":"A","allowOverlap":true},{"id":"b","name":"B","allowOverlap":"true"},{"id":"c","name":"C"}])");
	CHECK(facilities.at(0).allows_overlap);
	CHECK(!facilities.at(1).allows_overlap);
	CHECK(!facilities.at(2).allows_overlap);
}

AEDILIS_TEST(facility_json_has_the_keys_of_node_in_order) {
	const auto facilities = read(
		R"([{"equipment":["プロジェクタ",5,"ホワイトボード"],"capacity":8,"location":"本館2F","name":"会議室A","id":"room-a"},)"
		R"({"id":"lab-1","name":"実験室1","location":7,"capacity":"12","equipment":"none"},{"id":"x","name":"X","equipment":[]}])");
	CHECK(facility_json(facilities.at(0), false).dump()
		== R"({"id":"room-a","name":"会議室A","location":"本館2F","capacity":8,)"
		   R"("equipment":["プロジェクタ","ホワイトボード"],"allowOverlap":false})");
	CHECK(facility_json(facilities.at(1), true).dump() == R"({"id":"lab-1","name":"実験室1","allowOverlap":true})");
	CHECK(facility_json(facilities.at(2), false).dump() == R"({"id":"x","name":"X","equipment":[],"allowOverlap":false})");
}

AEDILIS_TEST(facility_json_writes_numbers_like_json_stringify) {
	const auto facilities = read(R"([{"id":"a","name":"A","capacity":0.1},{"id":"b","name":"B","capacity":1e21}])");
	CHECK(facility_json(facilities.at(0), false).at("capacity").dump() == "0.1");
	CHECK(facility_json(facilities.at(1), false).at("capacity").dump() == "1e+21");
}
