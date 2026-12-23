#pragma once
// Reading bound parameters and building rows, for the in-memory tables.
#include <charconv>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "persistence/row.hpp"
#include "persistence/sql_value.hpp"

namespace aedilis::testing {

// "" for SQL NULL.
inline std::string text_of(const persistence::SqlValue& value) {
	return std::string(value.view().value_or(std::string_view()));
}

inline std::optional<std::string> optional_text_of(const persistence::SqlValue& value) {
	if (!value.view()) return std::nullopt;
	return text_of(value);
}

inline std::int64_t number_of(const persistence::SqlValue& value) {
	const std::string text = text_of(value);
	std::int64_t number = 0;
	const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
	if (error != std::errc() || end != text.data() + text.size()) throw std::logic_error("not a number: " + text);
	return number;
}

inline persistence::Cell optional_cell(const std::optional<std::string>& text) {
	return text ? persistence::Cell(*text) : persistence::Cell(nullptr);
}

inline std::vector<persistence::Row> one_row(std::initializer_list<const char*> names,
	std::vector<persistence::Cell> cells) {
	std::vector<persistence::Row> rows;
	rows.emplace_back(std::make_shared<const persistence::ColumnNames>(names.begin(), names.end()), std::move(cells));
	return rows;
}

}
