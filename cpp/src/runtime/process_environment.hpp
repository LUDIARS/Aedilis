#pragma once
// Copy named variables out of the process environment (the only place the service reads the OS environment).
// Secrets come from the environment Excubitor injected; no .env file is read (runtime.md §6.4).
#include <span>
#include <string_view>

#include "runtime/environment.hpp"

namespace aedilis::runtime {

// Read each name once. Windows reads the UTF-16 environment and converts it to UTF-8 (as Node's process.env
// does), so non-ASCII values do not pass through the ANSI code page. A failing OS read throws std::system_error
// naming the failure only (never the value).
[[nodiscard]] Environment capture_process_environment(std::span<const std::string_view> names);

}
