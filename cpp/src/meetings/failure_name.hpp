#pragma once
// What the log says about an unexpected failure: its kind only. The message may quote data of a meeting or of a user.
#include <exception>
#include <string_view>

namespace aedilis::meetings {

// "DatabaseError", "CompositeError", "FetchError", "InvalidBookingContext" or "Error".
[[nodiscard]] std::string_view failure_name(const std::exception& error) noexcept;

}
