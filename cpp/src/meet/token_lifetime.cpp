#include "meet/token_lifetime.hpp"

#include <cmath>
#include <stdexcept>

#include "portus/util.hpp"

namespace aedilis::meet {

std::optional<double> read_lifetime(const portus::Json& answer) {
	const portus::Json& expires_in = answer.at("expires_in");
	if (!expires_in.is_number()) return std::nullopt;
	const double seconds = expires_in.as_number();
	if (!std::isfinite(seconds) || seconds <= 0) return std::nullopt;
	return seconds;
}

std::string expiry_time(std::int64_t now_ms, double lifetime_seconds) {
	constexpr double kMaxTimeMs = 8.64e15;	// the last moment of a JavaScript Date
	const double at = static_cast<double>(now_ms) + lifetime_seconds * 1000;
	if (!(at <= kMaxTimeMs)) throw std::out_of_range("the token of Google lives too long");
	return portus::iso_time(static_cast<std::int64_t>(at));
}

}
