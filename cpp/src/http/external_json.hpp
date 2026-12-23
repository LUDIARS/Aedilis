#pragma once
// Parsing JSON that comes from outside the process: request bodies, Cernere's answers, signed payloads.
// Every parse has a limit on its length, number of values and depth, charged to a Lorica budget before memory is
// taken (auth.md §10.3).
#include <cstddef>
#include <string_view>

#include "portus/json.hpp"

namespace aedilis::http {

struct JsonLimits {
	std::size_t max_bytes;
	std::size_t max_values;	// objects, arrays, strings, numbers, booleans and nulls; keys are not counted
	std::size_t max_depth;
};

// text must be UTF-8 (portus::utf8_decode_lossy reads bytes the way Node does).
// Throws portus::JsonError for a syntax error and portus::JsonLimitError when a limit is exceeded.
[[nodiscard]] portus::Json parse_external_json(std::string_view text, const JsonLimits& limits);

}
