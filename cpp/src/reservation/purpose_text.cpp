#include "reservation/purpose_text.hpp"

#include <cmath>

namespace aedilis::reservation {

namespace {

std::string driver_text(const portus::Json& value);

// An element in double quotes, with backslashes and quotes escaped.
std::string quoted_element(const std::string& text) {
	std::string quoted = "\"";
	for (const char c : text) {
		if (c == '\\' || c == '"') quoted += '\\';
		quoted += c;
	}
	return quoted += '"';
}

// The request body's depth limit bounds the recursion.
std::string array_literal(const portus::Json& array) {
	std::string literal = "{";
	for (const portus::Json& item : array.items()) {
		if (literal.size() > 1) literal += ',';
		if (item.is_null()) {
			literal += "NULL";
		} else if (item.is_array()) {
			literal += array_literal(item);
		} else {
			literal += quoted_element(driver_text(item));
		}
	}
	return literal += '}';
}

std::string driver_text(const portus::Json& value) {
	if (value.is_string()) return value.as_string();
	if (value.is_array()) return array_literal(value);
	// JSON has no infinity, but a number such as 1e400 is read as one.
	if (value.is_number() && std::isinf(value.as_number())) return value.as_number() > 0 ? "Infinity" : "-Infinity";
	return value.dump();
}

}

std::optional<std::string> changed_purpose(const portus::Json& value) {
	if (value.is_null()) return std::nullopt;
	return driver_text(value);
}

}
