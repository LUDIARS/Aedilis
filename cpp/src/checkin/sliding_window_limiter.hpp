#pragma once
// At most a number of uses for each key within a moving span of time (SlidingWindowLimiter, checkin.md §7.10).
// The state is in memory: a restart forgets it and processes do not share it.
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace aedilis::checkin {

// Thread-safety: thread-safe.
class SlidingWindowLimiter {
public:
	SlidingWindowLimiter(std::size_t limit, std::int64_t window_ms) noexcept : limit_(limit), window_ms_(window_ms) {}

	// Count one use at now_ms, or return false when the key has none left. A refused use does not count.
	[[nodiscard]] bool try_consume(const std::string& key, std::int64_t now_ms);

private:
	void forget_old_keys(std::int64_t now_ms);

	const std::size_t limit_;
	const std::int64_t window_ms_;
	std::mutex mutex_;
	std::unordered_map<std::string, std::vector<std::int64_t>> uses_;	// at most limit_ times for each key
};

}
