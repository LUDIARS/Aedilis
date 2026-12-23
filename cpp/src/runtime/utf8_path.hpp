#pragma once
// The one place UTF-8 strings and std::filesystem::path convert into each other (RULE_CODE_CPP §C2.13).
// Going through char8_t keeps Windows from reading the bytes in the ANSI code page.
#include <filesystem>
#include <string>
#include <string_view>

namespace aedilis::runtime {

[[nodiscard]] std::filesystem::path path_from_utf8(std::string_view utf8);
[[nodiscard]] std::string path_to_utf8(const std::filesystem::path& path);

}
