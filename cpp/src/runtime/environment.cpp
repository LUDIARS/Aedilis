#include "runtime/environment.hpp"

#include <utility>

#include "portus/text.hpp"

namespace aedilis::runtime {

Environment::Environment(Entries entries) : entries_(std::move(entries)) {}

std::optional<std::string_view> Environment::get(std::string_view name) const {
	const auto found = entries_.find(name);
	if (found == entries_.end()) return std::nullopt;
	return std::string_view(found->second);
}

std::optional<std::string_view> Environment::non_blank(std::string_view name) const {
	const std::optional<std::string_view> value = get(name);
	if (!value) return std::nullopt;
	const std::string_view trimmed = portus::ecma_trim(*value);
	if (trimmed.empty()) return std::nullopt;
	return trimmed;
}

}
