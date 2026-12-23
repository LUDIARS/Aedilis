#include "persistence/value_codec.hpp"

#include <charconv>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace aedilis::persistence {

namespace {

// The whole text must be one number.
template<class Number>
Number parse_number(const std::string& text) {
	Number value{};
	const char* const end = text.data() + text.size();
	const std::from_chars_result parsed = std::from_chars(text.data(), end, value);
	if (parsed.ec != std::errc() || parsed.ptr != end) throw std::runtime_error("Database number is malformed");
	return value;
}

std::int64_t parse_integer(const std::string& text) {
	const auto value = parse_number<std::int64_t>(text);
	if (value > kMaxSafeInteger || value < -kMaxSafeInteger) {
		throw std::range_error("Database integer exceeds supported range");
	}
	return value;
}

bool parse_bool(const std::string& text) {
	if (text == "t") return true;
	if (text == "f") return false;
	throw std::runtime_error("Database boolean is malformed");
}

}

Cell decode_cell(const std::optional<std::string>& text, std::uint32_t type_oid) {
	if (!text) return nullptr;
	switch (type_oid) {
	case kOidInt2:
	case kOidInt4:
	case kOidInt8:
		return parse_integer(*text);
	case kOidFloat4:
	case kOidFloat8:
		return parse_number<double>(*text);
	case kOidBool:
		return parse_bool(*text);
	case kOidText:
	case kOidVarchar:
	case kOidName:
	case kOidNumeric:
		return *text;
	default:
		throw std::runtime_error("Database column type is not supported");
	}
}

std::vector<Row> decode_rows(const portus::DbCommandResult& result) {
	auto names = std::make_shared<ColumnNames>();
	names->reserve(result.columns.size());
	for (const portus::DbColumn& column : result.columns) names->push_back(column.name);

	std::vector<Row> rows;
	rows.reserve(result.rows.size());
	for (const portus::DbRow& raw : result.rows) {
		if (raw.size() != result.columns.size()) throw std::runtime_error("Database row has another width");
		std::vector<Cell> cells;
		cells.reserve(raw.size());
		for (std::size_t i = 0; i < raw.size(); ++i) cells.push_back(decode_cell(raw[i], result.columns[i].type_oid));
		rows.emplace_back(names, std::move(cells));
	}
	return rows;
}

}
