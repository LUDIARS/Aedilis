#pragma once
// The console half of the service log (runtime.md §7.6). Node's console.* prints the message alone, so this
// sink prints the same line without a timestamp or level; the Vestigium file carries those.
#include <string>

#include "portus/log.hpp"

namespace aedilis::runtime {

// The message, followed by the record's fields as JSON when it has any, and a newline.
[[nodiscard]] std::string console_line(const portus::LogRecord& record);

// Info and below go to standard output, warn and above to standard error. Write failures are ignored.
// Thread-safety: thread-compatible (the service wraps it in portus::AsyncSink).
class ConsoleLineSink final : public portus::LogSink {
public:
	void write(const portus::LogRecord& record) override;
	void flush() override;
};

}
