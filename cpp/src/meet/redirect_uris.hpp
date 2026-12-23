#pragma once
// The addresses that GLab may have Google send people back to (parseExternalRedirectUris and allowedExternal;
// meet.md §7.1, §7.2). Each of them must also be registered on the Google OAuth client.
#include <string>
#include <string_view>
#include <vector>

namespace aedilis::meet {

// The addresses in a comma-separated list, without repetitions: HTTPS, or HTTP on this computer, with nothing after
// the path. Any other entry is dropped. An address that URL would rewrite (dot segments, characters to encode) counts
// as another one.
[[nodiscard]] std::vector<std::string> parse_redirect_uris(std::string_view list);

// uri as it is in allowed. Throws MeetingRefusal: 400 for text that is not an address, 403 for one that is not there.
[[nodiscard]] std::string require_redirect_uri(const std::vector<std::string>& allowed, std::string_view uri);

}
