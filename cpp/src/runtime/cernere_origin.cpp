#include "runtime/cernere_origin.hpp"

#include "portus/url.hpp"
#include "runtime/startup_error.hpp"

namespace aedilis::runtime {

namespace {

bool is_loopback(std::string_view host) {
	return host == "localhost" || host == "127.0.0.1" || host == "::1";
}

}

std::string cernere_origin(std::string_view base_url) {
	portus::Url url;
	// parse_url drops a fragment and folds an empty path, so those characters are looked for in the text.
	const bool is_origin = portus::parse_url(std::string(base_url), url) && url.target == "/"
		&& base_url.find_first_of("@?#\\") == std::string_view::npos;
	if (!is_origin) throw StartupError(kInvalidCernereOriginMessage);
	if (url.scheme == "https") throw StartupError(kUnsupportedCernereHttpsMessage);
	if (url.scheme != "http" || !is_loopback(url.host)) throw StartupError(kInvalidCernereOriginMessage);
	return url.origin();
}

}
