#pragma once
// JSON request bodies read the way Hono handlers do.
#include <optional>

#include "portus/http.hpp"
#include "portus/json.hpp"

namespace aedilis::http {

// Whether JavaScript's if (value) is taken: false for null, false, 0 and "".
[[nodiscard]] bool is_truthy(const portus::Json& value) noexcept;

// The body as JSON whatever its Content-Type, or nullopt where Node's
//   const body = await c.req.json().catch(() => null); if (!body) …
// takes the branch: not JSON, over the limits on values and depth, or not truthy. The result need not be an object;
// at() and find() on another type find nothing.
[[nodiscard]] std::optional<portus::Json> truthy_json_body(const portus::RequestContext& ctx);

}
