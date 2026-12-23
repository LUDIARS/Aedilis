#pragma once
// Every operation that GLab may delegate (README §2.1 rows 60–84). What is not here is refused before Cernere is asked.
#include <span>
#include <string_view>

#include "glab/glab_operation.hpp"

namespace aedilis::glab {

// In the order of the routes.
[[nodiscard]] std::span<const GlabOperation> glab_operations() noexcept;

// The operation a request is for, or null.
[[nodiscard]] const GlabOperation* find_operation(std::string_view method, std::string_view path);

}
