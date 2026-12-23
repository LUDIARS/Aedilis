#pragma once
// Waiting for something another thread does, with a limit so that a failing test ends.
#include <chrono>
#include <concepts>
#include <thread>

namespace aedilis::testing {

// True as soon as condition() is, false when it is still not after timeout.
template<std::predicate Condition>
[[nodiscard]] bool wait_until(Condition condition, std::chrono::milliseconds timeout = std::chrono::seconds(5)) {
	constexpr std::chrono::milliseconds kInterval{5};
	const auto deadline = std::chrono::steady_clock::now() + timeout;
	while (!condition()) {
		if (std::chrono::steady_clock::now() >= deadline) return false;
		std::this_thread::sleep_for(kInterval);
	}
	return true;
}

}
