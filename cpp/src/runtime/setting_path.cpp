#include "runtime/setting_path.hpp"

#include "portus/text.hpp"
#include "runtime/utf8_path.hpp"

namespace aedilis::runtime {

namespace {

std::filesystem::path without_trailing_separator(std::filesystem::path path) {
	// lexically_normal keeps "dir/" as "dir/" (an empty last element); path.resolve drops it.
	if (!path.has_filename() && path.has_relative_path()) return path.parent_path();
	return path;
}

}

std::filesystem::path resolve_setting_path(std::optional<std::string_view> value, const std::filesystem::path& cwd,
	std::string_view fallback_name) {
	const bool configured = value.has_value() && !portus::ecma_trim(*value).empty();
	const std::filesystem::path chosen = configured ? path_from_utf8(*value) : path_from_utf8(fallback_name);
	const std::filesystem::path absolute = chosen.is_absolute() ? chosen : cwd / chosen;
	return without_trailing_separator(absolute.lexically_normal());
}

}
