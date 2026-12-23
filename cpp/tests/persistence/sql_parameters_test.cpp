// postgresParameters (runtime.md §7.3, §9.2) and the text form of bound values.
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>

#include "persistence/sql_parameters.hpp"
#include "persistence/sql_value.hpp"
#include "support/test.hpp"

using aedilis::persistence::postgres_parameters;
using aedilis::persistence::SqlValue;

AEDILIS_TEST(placeholders_are_numbered_outside_quotes_and_comments) {
	CHECK(postgres_parameters("SELECT '?' AS \"?\", 'it''s ?' WHERE id=? -- ?\n AND name=? /* ? */")
		== "SELECT '?' AS \"?\", 'it''s ?' WHERE id=$1 -- ?\n AND name=$2 /* ? */");
	CHECK(postgres_parameters("") == "");
	CHECK(postgres_parameters("? -- ?") == "$1 -- ?");
	CHECK(postgres_parameters("SELECT ''?''") == "SELECT ''$1''");
	CHECK(postgres_parameters("a-b/c?") == "a-b/c$1");
}

AEDILIS_TEST(placeholders_past_nine_have_two_digits) {
	CHECK(postgres_parameters("??????????") == "$1$2$3$4$5$6$7$8$9$10");
}

AEDILIS_TEST(unclosed_literals_and_comments_are_refused) {
	CHECK_THROWS_MESSAGE(postgres_parameters("SELECT 'unterminated ?"), std::invalid_argument, "Invalid SQL literal");
	CHECK_THROWS_MESSAGE(postgres_parameters("SELECT 'a''"), std::invalid_argument, "Invalid SQL literal");
	CHECK_THROWS_MESSAGE(postgres_parameters("SELECT \"a"), std::invalid_argument, "Invalid SQL literal");
	CHECK_THROWS_MESSAGE(postgres_parameters("/* ?"), std::invalid_argument, "Invalid SQL comment");
	CHECK_THROWS_MESSAGE(postgres_parameters("/*/"), std::invalid_argument, "Invalid SQL comment");
}

AEDILIS_TEST(values_are_sent_as_javascript_writes_them) {
	CHECK(SqlValue("").view() == "");
	CHECK(SqlValue(std::string("text")).view() == "text");
	CHECK(!SqlValue(nullptr).view());
	CHECK(!SqlValue(std::optional<std::string>()).view());
	CHECK(SqlValue(0).view() == "0");
	CHECK(SqlValue(std::int64_t{-9007199254740991}).view() == "-9007199254740991");
	CHECK(SqlValue(0.1).view() == "0.1");
	CHECK(SqlValue(12.0).view() == "12");
	CHECK(SqlValue(1e21).view() == "1e+21");
	CHECK_THROWS_MESSAGE(SqlValue(std::numeric_limits<double>::infinity()), std::invalid_argument,
		"SQL number must be finite");
}
