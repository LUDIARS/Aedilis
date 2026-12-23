#pragma once
// Reading a configuration file that fits into memory.
#include <cstddef>
#include <filesystem>
#include <string>

namespace aedilis::runtime {

// The bytes of the file. Throws std::runtime_error with a fixed reason that does not name the path: "file cannot be
// opened", "file cannot be read" or "file is larger than <max_bytes> bytes".
[[nodiscard]] std::string read_small_file(const std::filesystem::path& path, std::size_t max_bytes);

}
