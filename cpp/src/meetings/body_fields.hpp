#pragma once
// Reading the JSON body of a meeting request (validation.ts; meetings-core.md §7.1). Every refusal is a 400.
#include <cstddef>
#include <cstdint>
#include <string>

#include "portus/http.hpp"
#include "portus/json.hpp"

namespace aedilis::meetings {

enum class TextRule {
	MayBeEmpty,
	Required,	// something other than white space
};

// The body, which must be a JSON object. Throws MeetingRefusal, or portus::JsonError for a body that is not JSON.
[[nodiscard]] portus::Json object_body(const portus::RequestContext& ctx);

// value itself. Throws MeetingRefusal unless it is an object.
[[nodiscard]] const portus::Json& require_object(const portus::Json& value);

// The trimmed text. The length is that of the untrimmed text in UTF-16 units, as String.length counts.
// Throws MeetingRefusal naming max_length.
[[nodiscard]] std::string read_text(const portus::Json& value, std::size_t max_length, TextRule rule);

// The version a change was made on: a safe integer from 1. Throws MeetingRefusal.
[[nodiscard]] std::int64_t read_revision(const portus::Json& value);

}
