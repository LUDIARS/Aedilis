#pragma once
// AEDILIS_PORT (runtime.md §2.1 step 3.2 and §6.1): `Number(process.env.AEDILIS_PORT ?? 17502)`.
#include <cstddef>
#include <optional>
#include <string_view>

namespace aedilis::runtime {

inline constexpr int kDefaultPort = 17502;
// Longer values cannot be a port; they are refused before Number() is applied.
inline constexpr std::size_t kMaxPortSettingBytes = 64;
inline constexpr std::string_view kInvalidPortMessage = "[aedilis] AEDILIS_PORT must be an integer between 0 and 65535";

// The configured port. Unset gives 17502. A set value is read like JavaScript's Number(): surrounding
// whitespace is ignored, "" is 0 (any free port), and hexadecimal, octal and binary literals are accepted.
// Node then refuses a value that is not an integer in 0..65535 when it listens; here that is a StartupError
// with kInvalidPortMessage (the value is not repeated).
[[nodiscard]] int configured_port(std::optional<std::string_view> value);

}
