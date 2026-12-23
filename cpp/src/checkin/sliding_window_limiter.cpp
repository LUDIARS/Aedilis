#include "checkin/sliding_window_limiter.hpp"

namespace aedilis::checkin {

namespace {

// Looking for old keys costs a pass over all of them, so it waits until there are this many.
constexpr std::size_t kMinKeysToForget = 1024;

}

bool SlidingWindowLimiter::try_consume(const std::string& key, std::int64_t now_ms) {
	const std::lock_guard lock(mutex_);
	std::vector<std::int64_t>& uses = uses_[key];
	std::erase_if(uses, [&](std::int64_t used_at) { return now_ms - used_at >= window_ms_; });
	if (uses.size() >= limit_) return false;
	uses.push_back(now_ms);
	forget_old_keys(now_ms);
	return true;
}

void SlidingWindowLimiter::forget_old_keys(std::int64_t now_ms) {
	if (uses_.size() < kMinKeysToForget) return;
	std::erase_if(uses_, [&](const auto& entry) {
		// The newest use is the last one.
		return entry.second.empty() || now_ms - entry.second.back() >= window_ms_;
	});
}

}
