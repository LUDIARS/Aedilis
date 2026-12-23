#include "runtime/cernere_origin.hpp"

#include <optional>

#include "runtime/service_origin.hpp"
#include "runtime/startup_error.hpp"

namespace aedilis::runtime {

std::string cernere_origin(std::string_view base_url) {
	const std::optional<portus::Url> url = parse_service_origin(base_url);
	if (!url) throw StartupError(kInvalidCernereOriginMessage);
	if (url->scheme == "https") throw StartupError(kUnsupportedCernereHttpsMessage);
	if (url->scheme != "http" || !is_loopback(*url)) throw StartupError(kInvalidCernereOriginMessage);
	return url->origin();
}

}
