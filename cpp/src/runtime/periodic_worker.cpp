#include "runtime/periodic_worker.hpp"

#include <utility>

namespace aedilis::runtime {

PeriodicWorker::PeriodicWorker(std::chrono::milliseconds interval, std::function<void()> work)
	: interval_(interval), work_(std::move(work)), thread_([this] { run(); }) {}

PeriodicWorker::~PeriodicWorker() {
	stop();
}

void PeriodicWorker::stop() {
	{
		const std::scoped_lock lock(mutex_);
		is_stopping_ = true;
	}
	changed_.notify_all();
	if (thread_.joinable()) thread_.join();
}

void PeriodicWorker::run() {
	std::unique_lock lock(mutex_);
	while (!changed_.wait_for(lock, interval_, [this] { return is_stopping_; })) {
		lock.unlock();
		work_();
		lock.lock();
	}
}

}
