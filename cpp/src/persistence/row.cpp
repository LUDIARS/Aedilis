#include "persistence/row.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace aedilis::persistence {

namespace {

template<class T>
const T& value_as(const Cell& cell, std::string_view column) {
	if (const T* const value = std::get_if<T>(&cell)) return *value;
	throw std::logic_error("database column has another type: " + std::string(column));
}

portus::Json cell_json(const Cell& cell) {
	return std::visit([](const auto& value) { return portus::Json(value); }, cell);
}

}

Row::Row(std::shared_ptr<const ColumnNames> names, std::vector<Cell> cells)
	: names_(std::move(names)), cells_(std::move(cells)) {
	if (names_ == nullptr || names_->size() != cells_.size()) throw std::logic_error("database row has another width");
}

const Cell& Row::cell(std::string_view column) const {
	const auto name = std::ranges::find(*names_, column);
	if (name == names_->end()) throw std::logic_error("database column is missing: " + std::string(column));
	return cells_[static_cast<std::size_t>(name - names_->begin())];
}

bool Row::is_null(std::string_view column) const {
	return std::holds_alternative<std::nullptr_t>(cell(column));
}

const std::string& Row::text(std::string_view column) const {
	return value_as<std::string>(cell(column), column);
}

std::int64_t Row::integer(std::string_view column) const {
	return value_as<std::int64_t>(cell(column), column);
}

double Row::real(std::string_view column) const {
	return value_as<double>(cell(column), column);
}

std::optional<std::string> Row::optional_text(std::string_view column) const {
	if (is_null(column)) return std::nullopt;
	return text(column);
}

std::optional<std::int64_t> Row::optional_integer(std::string_view column) const {
	if (is_null(column)) return std::nullopt;
	return integer(column);
}

portus::Json Row::to_json() const {
	portus::Json json = portus::Json::object();
	for (std::size_t i = 0; i < cells_.size(); ++i) json.set((*names_)[i], cell_json(cells_[i]));
	return json;
}

}
