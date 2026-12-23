#include "persistence/serial_queue.hpp"

#include <stdexcept>

namespace aedilis::persistence {

SerialQueue::Turn::Turn(SerialQueue& queue) : queue_(queue) {
	queue_.enter();
}

SerialQueue::Turn::~Turn() {
	queue_.leave();
}

std::uint64_t SerialQueue::waiting() const {
	const std::scoped_lock lock(mutex_);
	const std::uint64_t running = holder_ == std::thread::id() ? 0 : 1;
	return next_ticket_ - serving_ - running;
}

void SerialQueue::enter() {
	std::unique_lock lock(mutex_);
	if (holder_ == std::this_thread::get_id()) {
		throw std::logic_error("database operation started inside another one; use the transaction's session");
	}
	const std::uint64_t ticket = next_ticket_++;
	changed_.wait(lock, [this, ticket] { return serving_ == ticket; });
	holder_ = std::this_thread::get_id();
}

void SerialQueue::leave() noexcept {
	{
		const std::scoped_lock lock(mutex_);
		holder_ = std::thread::id();
		++serving_;
	}
	changed_.notify_all();
}

}
