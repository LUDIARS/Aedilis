#pragma once
// One operation at a time, in the order of arrival (Node's ConnectionQueue, runtime.md §3.2).
// A std::mutex does not promise that order.
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>

namespace aedilis::persistence {

// Thread-safety: thread-safe. The queue must outlive its turns.
class SerialQueue {
public:
	// Held while the operation runs; destruction starts the next one.
	class [[nodiscard]] Turn {
	public:
		// Blocks until every earlier turn has ended. Throws std::logic_error when this thread already holds a
		// turn: waiting would never end.
		explicit Turn(SerialQueue& queue);
		~Turn();
		Turn(const Turn&) = delete;
		Turn& operator=(const Turn&) = delete;

	private:
		SerialQueue& queue_;
	};

	SerialQueue() = default;
	SerialQueue(const SerialQueue&) = delete;
	SerialQueue& operator=(const SerialQueue&) = delete;

	// Turns that have arrived and not started.
	[[nodiscard]] std::uint64_t waiting() const;

private:
	void enter();
	void leave() noexcept;

	mutable std::mutex mutex_;
	std::condition_variable changed_;
	std::uint64_t next_ticket_ = 0;
	std::uint64_t serving_ = 0;
	std::thread::id holder_;
};

}
