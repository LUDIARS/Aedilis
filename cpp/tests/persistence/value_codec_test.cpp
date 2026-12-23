// PostgreSQL text to typed cells and rows (runtime.md §3.4).
#include <optional>
#include <stdexcept>
#include <string>

#include "persistence/value_codec.hpp"
#include "support/test.hpp"

using namespace aedilis::persistence;

namespace {

Cell decode(const char* text, std::uint32_t oid) {
	return decode_cell(std::string(text), oid);
}

Row sample_row() {
	portus::DbCommandResult result;
	result.columns = {{"id", kOidText}, {"count", kOidInt8}, {"distance_m", kOidFloat8}, {"note", kOidText}};
	result.rows = {{"a", "3", "12.5", std::nullopt}};
	return decode_rows(result).at(0);
}

}

AEDILIS_TEST(integers_keep_the_safe_range_of_javascript) {
	CHECK(decode("9007199254740991", kOidInt8) == Cell(std::int64_t{9007199254740991}));
	CHECK(decode("-9007199254740991", kOidInt8) == Cell(std::int64_t{-9007199254740991}));
	CHECK_THROWS_MESSAGE(decode("9007199254740992", kOidInt8), std::range_error,
		"Database integer exceeds supported range");
	CHECK_THROWS_MESSAGE(decode("-9007199254740992", kOidInt8), std::range_error,
		"Database integer exceeds supported range");
	CHECK_THROWS_MESSAGE(decode("1x", kOidInt4), std::runtime_error, "Database number is malformed");
}

AEDILIS_TEST(other_types_follow_the_parsers_of_node) {
	CHECK(decode("0.1", kOidFloat8) == Cell(0.1));
	CHECK(decode("1e+20", kOidFloat8) == Cell(1e20));
	CHECK(decode("t", kOidBool) == Cell(true));
	CHECK(decode("12.50", kOidNumeric) == Cell(std::string("12.50")));
	CHECK(decode("", kOidText) == Cell(std::string()));
	CHECK(decode_cell(std::nullopt, kOidInt8) == Cell(nullptr));
	constexpr std::uint32_t json_oid = 114;
	CHECK_THROWS_MESSAGE(decode("{}", json_oid), std::runtime_error, "Database column type is not supported");
}

AEDILIS_TEST(rows_are_read_by_column_name) {
	const Row row = sample_row();
	CHECK(row.text("id") == "a");
	CHECK(row.integer("count") == 3);
	CHECK(row.real("distance_m") == 12.5);
	CHECK(row.is_null("note"));
	CHECK(!row.optional_text("note"));
	CHECK(row.optional_integer("count") == 3);
	CHECK(row.to_json().dump() == R"({"id":"a","count":3,"distance_m":12.5,"note":null})");
}

AEDILIS_TEST(reading_a_row_wrongly_is_a_logic_error) {
	const Row row = sample_row();
	CHECK_THROWS_MESSAGE(row.text("missing"), std::logic_error, "database column is missing: missing");
	CHECK_THROWS_MESSAGE(row.text("count"), std::logic_error, "database column has another type: count");
	CHECK_THROWS_MESSAGE(row.text("note"), std::logic_error, "database column has another type: note");
}
