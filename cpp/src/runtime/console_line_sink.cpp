#include "runtime/console_line_sink.hpp"

#include <cstdio>

namespace aedilis::runtime {

std::string console_line(const portus::LogRecord& record) {
	std::string line = record.msg;
	if (!record.fields.members().empty()) {
		line += ' ';
		line += record.fields.dump();
	}
	line += '\n';
	return line;
}

void ConsoleLineSink::write(const portus::LogRecord& record) {
	const std::string line = console_line(record);
	std::FILE* const stream = record.level >= portus::LogLevel::Warn ? stderr : stdout;
	// A closed console must not stop the service.
	static_cast<void>(std::fwrite(line.data(), 1, line.size(), stream));
}

void ConsoleLineSink::flush() {
	static_cast<void>(std::fflush(stdout));
	static_cast<void>(std::fflush(stderr));
}

}
