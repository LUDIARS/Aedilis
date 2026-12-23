#pragma once
// Directory and file settings that default to a name under the working directory
// (AEDILIS_DATA → <cwd>/data, AEDILIS_FACILITIES → <cwd>/facilities.json; runtime.md §6.1).
#include <filesystem>
#include <optional>
#include <string_view>

namespace aedilis::runtime {

// Node: `resolve(value && value.trim() ? value : join(ROOT, fallback_name))`. A value that is unset or blank after
// an ECMAScript trim gives cwd/fallback_name. Otherwise the untrimmed value is resolved against cwd. Either way
// the result is absolute and lexically normal ("." and ".." folded) without a trailing separator, as path.resolve.
[[nodiscard]] std::filesystem::path resolve_setting_path(std::optional<std::string_view> value,
	const std::filesystem::path& cwd, std::string_view fallback_name);

}
