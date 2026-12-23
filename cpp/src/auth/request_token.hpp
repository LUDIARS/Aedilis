#pragma once
// The Cernere token a request carries (extractToken, auth.md §2.3.1, §7.1).
#include <optional>
#include <stdexcept>
#include <string>

#include "portus/http_message.hpp"

namespace aedilis::auth {

// decodeURIComponent failed on the cernere_token cookie. Node lets the URIError reach the router, so an endpoint
// that requires a login answers 500 and an endpoint with an optional login treats the caller as anonymous.
class MalformedTokenCookie : public std::runtime_error {
public:
	MalformedTokenCookie() : std::runtime_error("malformed cernere_token cookie") {}
};

// "Authorization: Bearer <token>" (scheme in any case, one space), otherwise the first non-empty cernere_token
// cookie, percent-decoded. A bearer header wins even when its token is empty: the result is then "".
// nullopt when there is neither. Throws MalformedTokenCookie.
[[nodiscard]] std::optional<std::string> request_token(const portus::Headers& headers);

}
