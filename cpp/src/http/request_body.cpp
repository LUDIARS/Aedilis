#include "http/request_body.hpp"

#include <cstddef>

#include "http/external_json.hpp"
#include "portus/text.hpp"

namespace aedilis::http {

namespace {

// The server has limited the body before this. Invalid UTF-8 becomes U+FFFD, so the text can be three times longer.
constexpr std::size_t kMaxTextPerByte = 3;
constexpr std::size_t kMaxBodyValues = 65536;
constexpr std::size_t kMaxBodyDepth = 64;

}

bool is_truthy(const portus::Json& value) noexcept {
	if (value.is_bool()) return value.as_bool();
	if (value.is_number()) return value.as_number() != 0;
	if (value.is_string()) return !value.as_string().empty();
	return !value.is_null();
}

portus::Json json_body(const portus::RequestContext& ctx) {
	const JsonLimits limits{.max_bytes = kMaxTextPerByte * ctx.body.size(), .max_values = kMaxBodyValues,
		.max_depth = kMaxBodyDepth};
	return parse_external_json(portus::utf8_decode_lossy(ctx.body), limits);
}

std::optional<portus::Json> truthy_json_body(const portus::RequestContext& ctx) {
	try {
		portus::Json body = json_body(ctx);
		if (is_truthy(body)) return body;
	} catch (const portus::JsonError&) {
		// Unreadable counts as null.
	}
	return std::nullopt;
}

}
