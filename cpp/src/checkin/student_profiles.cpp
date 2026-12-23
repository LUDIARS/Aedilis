#include "checkin/student_profiles.hpp"

#include <algorithm>
#include <exception>
#include <iterator>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

namespace aedilis::checkin {

namespace {

using Clock = std::chrono::steady_clock;

// The people still to be looked up and what was found, shared by the threads that ask.
class Lookup {
public:
	Lookup(const cernere::ProjectRequest& ask_cernere, const std::set<std::string>& user_ids,
		const portus::Logger& log, Clock::time_point last_start)
		: ask_cernere_(ask_cernere), log_(log), last_start_(last_start), next_(user_ids.begin()), end_(user_ids.end()) {}

	// Look up one person after another until none is left or the time is over.
	void run() {
		while (const std::string* const user_id = take()) look_up(*user_id);
	}

	// Call after every run() has returned.
	[[nodiscard]] StudentProfiles finish() {
		const auto skipped = std::distance(next_, end_);
		if (skipped > 0) {
			log_.warn("[aedilis] vantan_user profile lookup ran out of time for " + std::to_string(skipped) + " users");
		}
		return std::move(found_);
	}

private:
	const std::string* take() {
		const std::lock_guard lock(mutex_);
		if (next_ == end_ || Clock::now() > last_start_) return nullptr;
		return &*next_++;
	}

	void look_up(const std::string& user_id) {
		try {
			std::optional<cernere::VantanUserProfile> profile = cernere::get_vantan_user_profile(ask_cernere_, user_id);
			if (!profile) return;
			const std::lock_guard lock(mutex_);
			found_.emplace(user_id, std::move(*profile));
		} catch (const std::exception& error) {
			log_.warn("[aedilis] vantan_user profile lookup failed for " + user_id + ": " + error.what());
		}
	}

	const cernere::ProjectRequest& ask_cernere_;
	const portus::Logger& log_;
	const Clock::time_point last_start_;
	std::mutex mutex_;
	std::set<std::string>::const_iterator next_;
	const std::set<std::string>::const_iterator end_;
	StudentProfiles found_;
};

}

StudentProfiles find_student_profiles(const cernere::ProjectRequest& ask_cernere, const std::set<std::string>& user_ids,
	const portus::Logger& log, const ProfileLookupLimits& limits) {
	if (user_ids.empty()) return {};
	Lookup lookup(ask_cernere, user_ids, log, Clock::now() + limits.time_to_start);
	{
		// Each thread mostly waits for Cernere. Leaving the block joins them.
		std::vector<std::jthread> threads;
		const std::size_t count = std::min(limits.max_concurrent, user_ids.size());
		threads.reserve(count);
		for (std::size_t i = 0; i < count; ++i) threads.emplace_back([&lookup] { lookup.run(); });
	}
	return lookup.finish();
}

}
