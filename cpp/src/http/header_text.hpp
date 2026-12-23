#pragma once
// Request header values as the strings Node sees: one Latin-1 character per byte (auth.md §2.3.1, §7.8).
#include <optional>
#include <string>
#include <string_view>

#include "portus/http_message.hpp"

namespace aedilis::http {

// \s of a JavaScript regular expression within Latin-1: 0x09–0x0D, 0x20 and 0xA0.
[[nodiscard]] bool is_latin1_space(char c) noexcept;

// String.prototype.trim on a Latin-1 string. The view borrows text.
[[nodiscard]] std::string_view trim_latin1(std::string_view text) noexcept;

// The UTF-8 encoding of a Latin-1 string. Node signs and hashes header values in this form.
[[nodiscard]] std::string utf8_from_latin1(std::string_view bytes);

// The value of a header (lower-case name) with repeated headers joined by ", ". nullopt when it is absent or
// empty: Node tests these values for truthiness.
[[nodiscard]] std::optional<std::string> header_value(const portus::Headers& headers, std::string_view lower_name);

// The cookie header, with repeated headers joined by "; " as the Fetch Headers class does. Empty when absent.
[[nodiscard]] std::string cookie_header(const portus::Headers& headers);

}
