#pragma once
// Work that is done again and again in the background (setInterval in Node).
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace aedilis::runtime {

// Calls work on a thread of its own, first after one interval. The next interval starts when work has returned.
class PeriodicWorker {
public:
	// work must not throw.
	PeriodicWorker(std::chrono::milliseconds interval, std::function<void()> work);
	~PeriodicWorker();	// stop()
	PeriodicWorker(const PeriodicWorker&) = delete;
	PeriodicWorker& operator=(const PeriodicWorker&) = delete;

	// Wait until work has returned and never call it again. Make a long call return early before this.
	void stop();

private:
	void run();

	const std::chrono::milliseconds interval_;
	const std::function<void()> work_;
	std::mutex mutex_;
	std::condition_variable changed_;
	bool is_stopping_ = false;
	std::thread thread_;	// last: it uses the members above
};

}
