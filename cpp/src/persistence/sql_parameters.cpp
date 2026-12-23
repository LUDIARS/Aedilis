#include "persistence/sql_parameters.hpp"

#include <cstddef>
#include <stdexcept>

namespace aedilis::persistence {

namespace {

// The position after the closing quote of the literal that starts at `start`.
std::size_t end_of_literal(std::string_view sql, std::size_t start) {
	const char quote = sql[start];
	std::size_t at = start + 1;
	for (;;) {
		const std::size_t close = sql.find(quote, at);
		if (close == std::string_view::npos) throw std::invalid_argument("Invalid SQL literal");
		if (close + 1 >= sql.size() || sql[close + 1] != quote) return close + 1;
		at = close + 2;	// a doubled quote is an escaped quote
	}
}

// The position after the line's '\n', or the end of the text.
std::size_t end_of_line_comment(std::string_view sql, std::size_t start) {
	const std::size_t newline = sql.find('\n', start);
	return newline == std::string_view::npos ? sql.size() : newline + 1;
}

std::size_t end_of_block_comment(std::string_view sql, std::size_t start) {
	const std::size_t close = sql.find("*/", start + 2);
	if (close == std::string_view::npos) throw std::invalid_argument("Invalid SQL comment");
	return close + 2;
}

// The position after the literal or comment that starts at `at`, or `at` when neither starts there.
std::size_t end_of_verbatim(std::string_view sql, std::size_t at) {
	const std::string_view rest = sql.substr(at);
	if (rest.starts_with('\'') || rest.starts_with('"')) return end_of_literal(sql, at);
	if (rest.starts_with("--")) return end_of_line_comment(sql, at);
	if (rest.starts_with("/*")) return end_of_block_comment(sql, at);
	return at;
}

}

std::string postgres_parameters(std::string_view sql) {
	std::string result;
	result.reserve(sql.size());
	std::size_t parameters = 0;
	std::size_t at = 0;
	while (at < sql.size()) {
		const std::size_t end = end_of_verbatim(sql, at);
		if (end != at) {
			result += sql.substr(at, end - at);
			at = end;
			continue;
		}
		if (sql[at] == '?') {
			result += '$';
			result += std::to_string(++parameters);
		} else {
			result += sql[at];
		}
		++at;
	}
	return result;
}

}
