#pragma once
// One result row with column names and typed values, like the row objects of Node's pg (runtime.md §3.4).
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "portus/json.hpp"

namespace aedilis::persistence {

// SQL NULL, bool, int2/int4/int8 (within ±(2^53 − 1)), float4/float8, and text.
using Cell = std::variant<std::nullptr_t, bool, std::int64_t, double, std::string>;
using ColumnNames = std::vector<std::string>;

// Reading a column that the statement does not return, or as another type, is a mistake in the calling code and
// throws std::logic_error. So does reading NULL through text, integer or real.
class Row {
public:
	// names is shared by the rows of one result and has as many entries as cells.
	Row(std::shared_ptr<const ColumnNames> names, std::vector<Cell> cells);

	[[nodiscard]] bool is_null(std::string_view column) const;
	[[nodiscard]] const std::string& text(std::string_view column) const;
	[[nodiscard]] std::int64_t integer(std::string_view column) const;
	[[nodiscard]] double real(std::string_view column) const;
	[[nodiscard]] std::optional<std::string> optional_text(std::string_view column) const;
	[[nodiscard]] std::optional<std::int64_t> optional_integer(std::string_view column) const;

	// The row as JSON, keys in column order (Node returns rows of `SELECT *` as they are).
	[[nodiscard]] portus::Json to_json() const;

private:
	[[nodiscard]] const Cell& cell(std::string_view column) const;

	std::shared_ptr<const ColumnNames> names_;
	std::vector<Cell> cells_;
};

}
