#pragma once
// UTF-16 to UTF-8 for the strings the operating system hands over as UTF-16 (Windows environment values).
#include <string>
#include <string_view>

namespace aedilis::runtime {

// Encode UTF-16 code units as UTF-8. A surrogate pair becomes one 4-byte sequence; an unpaired
// surrogate becomes U+FFFD (EF BF BD), so the result is always valid UTF-8.
[[nodiscard]] std::string utf8_from_utf16(std::u16string_view units);

}
