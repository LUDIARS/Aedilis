#include "meetings/request_rate.hpp"

#include "meetings/meeting_refusal.hpp"

namespace aedilis::meetings {

void RequestRate::count(const std::string& address, std::int64_t now_ms) {
	const std::scoped_lock lock(mutex_);
	std::erase_if(windows_, [now_ms](const auto& entry) { return entry.second.ends_at <= now_ms; });
	if (!windows_.contains(address) && windows_.size() >= kMaxRatedAddresses) {
		throw MeetingRefusal(429, "時間をおいて再度お試しください");
	}
	Window& window = windows_.try_emplace(address, Window{0, now_ms + kRateWindowMs}).first->second;
	if (window.count >= kMaxChangesPerWindow) {
		throw MeetingRefusal(429, "操作が多すぎます。1分後にお試しください");
	}
	++window.count;
}

}
