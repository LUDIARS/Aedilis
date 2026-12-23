#include "runtime/service_origin.hpp"

#include <string>

namespace aedilis::runtime {

std::optional<portus::Url> parse_service_origin(std::string_view text) {
	portus::Url url;
	// parse_url drops a fragment and folds an empty path, so those characters are looked for in the text.
	if (!portus::parse_url(std::string(text), url) || url.target != "/"
		|| text.find_first_of("@?#\\") != std::string_view::npos) {
		return std::nullopt;
	}
	return url;
}

bool is_loopback(const portus::Url& url) noexcept {
	return url.host == "localhost" || url.host == "127.0.0.1" || url.host == "::1";
}

}
