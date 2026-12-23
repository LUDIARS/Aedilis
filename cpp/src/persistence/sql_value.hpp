#pragma once
// One bound parameter in the text form Node's pg sends: String(value), or SQL NULL.
#include <concepts>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "portus/db.hpp"

namespace aedilis::persistence {

// Conversions are implicit so a call reads like Node's: db.run("… VALUES (?, ?)", {id, created_at}).
class SqlValue {
public:
	SqlValue(std::nullptr_t) noexcept {}
	SqlValue(std::string text) noexcept : text_(std::move(text)) {}
	SqlValue(std::string_view text) : text_(std::string(text)) {}
	SqlValue(const char* text) : text_(std::string(text)) {}
	// nullopt is SQL NULL; an empty string stays an empty string.
	SqlValue(std::optional<std::string> text) noexcept : text_(std::move(text)) {}
	template<std::integral Integer>
		requires(!std::same_as<Integer, bool> && !std::same_as<Integer, char>)
	SqlValue(Integer number) : text_(std::to_string(number)) {}
	// Shortest round-trip text, as String(number) in JavaScript. Throws std::invalid_argument unless finite.
	SqlValue(double number);
	// The schema stores flags as 0 and 1: write the number.
	SqlValue(bool) = delete;

	// Borrowed from this value.
	[[nodiscard]] portus::DbText view() const noexcept {
		return text_ ? portus::DbText(std::string_view(*text_)) : std::nullopt;
	}

private:
	std::optional<std::string> text_;
};

using SqlValues = std::vector<SqlValue>;

}
