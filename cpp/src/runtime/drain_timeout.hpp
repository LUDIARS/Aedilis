#pragma once
// How long a stop waits for requests in progress (runtime.md §2.10). Node waits without a limit.
#include "portus/stop_signal.hpp"

namespace aedilis::runtime {

// Longer than the slowest handler step (a database statement or an outbound call, 10 s each).
inline constexpr int kDrainTimeoutMs = 30000;
// Windows ends the process about 5 s after the console closes, the user logs off or the system shuts down.
inline constexpr int kConsoleEndingDrainTimeoutMs = 3000;

[[nodiscard]] constexpr int drain_timeout_ms(portus::StopReason reason) noexcept {
	switch (reason) {
	case portus::StopReason::Close:
	case portus::StopReason::Logoff:
	case portus::StopReason::Shutdown:
		return kConsoleEndingDrainTimeoutMs;
	case portus::StopReason::Interrupt:
	case portus::StopReason::Terminate:
	case portus::StopReason::Break:
	case portus::StopReason::Requested:
		return kDrainTimeoutMs;
	}
	return kDrainTimeoutMs;
}

}
