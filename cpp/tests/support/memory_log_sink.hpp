#pragma once
// Keeps log records in memory so a test can read what was logged.
#include <mutex>
#include <vector>

#include "portus/log.hpp"

namespace aedilis::testing {

class MemoryLogSink final : public portus::LogSink {
public:
	void write(const portus::LogRecord& record) override {
		const std::lock_guard lock(mutex_);
		records_.push_back(record);
	}

	[[nodiscard]] std::vector<portus::LogRecord> records() const {
		const std::lock_guard lock(mutex_);
		return records_;
	}

private:
	mutable std::mutex mutex_;
	std::vector<portus::LogRecord> records_;
};

}
