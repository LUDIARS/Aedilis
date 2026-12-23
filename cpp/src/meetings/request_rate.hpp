#pragma once
// How often one address may change something in the meetings (meetings-session.md §7.10). The state is in memory: a
// restart forgets it and processes do not share it. Behind a reverse proxy all callers share the proxy's address.
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>

namespace aedilis::meetings {

inline constexpr int kMaxChangesPerWindow = 120;
inline constexpr std::int64_t kRateWindowMs = 60'000;	// from the first change of an address
inline constexpr std::size_t kMaxRatedAddresses = 10'000;

// Thread-safety: thread-safe.
class RequestRate {
public:
	// Count one change. Throws MeetingRefusal (429) when the address has made too many, or when too many addresses
	// are being counted already.
	void count(const std::string& address, std::int64_t now_ms);

private:
	struct Window {
		int count = 0;
		std::int64_t ends_at = 0;
	};

	std::mutex mutex_;
	std::unordered_map<std::string, Window> windows_;	// by address
};

}
