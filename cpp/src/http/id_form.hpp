#pragma once
// The form of IDs in paths.
#include <string_view>

namespace aedilis::http {

// /^[0-9a-f-]{36}$/i: what Node takes for the ID of a meeting, an answer or a reservation. It need not be a UUID.
[[nodiscard]] bool has_id_form(std::string_view text) noexcept;

}
