#pragma once
// Whether a request target is already in the form WHATWG URL gives it (auth.md §10.4-8, glab.md §10.3-12).
// Node compares signed paths with new URL(...).pathname + search. C++ compares the target as received, so a
// target that URL would rewrite is refused wherever a signature or a digest covers the path.
#include <string_view>

namespace aedilis::http {

// True when new URL(target, "https://host") keeps the host and pathname + search equals target: a path without
// dot segments, backslashes, a fragment, an empty query or characters that URL would percent-encode. "^" in the
// path is refused because its treatment depends on the Node version.
[[nodiscard]] bool is_canonical_request_target(std::string_view target) noexcept;

}
