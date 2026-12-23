#include "http/external_json.hpp"

#include <optional>
#include <stdexcept>

#include "lorica/checked_size.hpp"
#include "lorica/input_budget.hpp"

namespace aedilis::http {

namespace {

// What Json::parse charges besides the text itself (Portus spec/feature/json-stringify.md), per value:
// 16 bytes for a string and for its key, container growth below four slots, and two index nodes.
constexpr std::size_t kIndexNodeBytes = 4 * sizeof(void*) + sizeof(std::size_t);
constexpr std::size_t kBytesPerValue = 2 * 16 + 4 * sizeof(portus::Json::Member) + 2 * kIndexNodeBytes;
constexpr std::size_t kAllocationsPerValue = 6;

lorica::budget_limits budget_for(const JsonLimits& limits) {
	const std::optional<std::size_t> value_bytes = lorica::checked_multiply(limits.max_values, kBytesPerValue);
	const std::optional<std::size_t> bytes =
		value_bytes ? lorica::checked_add(limits.max_bytes, *value_bytes) : std::nullopt;
	const std::optional<std::size_t> allocations = lorica::checked_multiply(limits.max_values, kAllocationsPerValue);
	if (!bytes || !allocations) throw std::length_error("JSON limits are too large");
	return {.bytes = *bytes, .elements = limits.max_values, .allocations = *allocations, .depth = limits.max_depth};
}

}

portus::Json parse_external_json(std::string_view text, const JsonLimits& limits) {
	lorica::input_budget budget(budget_for(limits));
	portus::JsonParseLimits parse;
	parse.max_bytes = limits.max_bytes;
	parse.max_values = limits.max_values;
	parse.max_depth = limits.max_depth;
	parse.budget = &budget;
	return portus::Json::parse(text, parse);
}

}
