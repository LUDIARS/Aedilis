#include "runtime/listen_port.hpp"

#include <cmath>
#include <cstddef>
#include <span>
#include <string>

#include "lorica/byte_view.hpp"
#include "portus/text.hpp"
#include "runtime/startup_error.hpp"

namespace aedilis::runtime {

namespace {

constexpr double kMaxPort = 65535.0;

}

int configured_port(std::optional<std::string_view> value) {
	if (!value) return kDefaultPort;
	const std::span<const std::byte> bytes = std::as_bytes(std::span<const char>(value->data(), value->size()));
	if (!lorica::byte_view::make(bytes.data(), bytes.size(), kMaxPortSettingBytes)) {
		throw StartupError(std::string(kInvalidPortMessage));
	}
	const std::optional<double> number = portus::js_number(*value);
	// Node's validatePort: +port must equal (+port >>> 0) and be at most 0xFFFF (so -0 is 0).
	if (!number || !std::isfinite(*number) || *number < 0.0 || *number > kMaxPort || std::trunc(*number) != *number) {
		throw StartupError(std::string(kInvalidPortMessage));
	}
	return static_cast<int>(*number);
}

}
