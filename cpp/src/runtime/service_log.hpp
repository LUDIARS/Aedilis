#pragma once
// The service's loggers (runtime.md §7.6): the console plus <VESTIGIUM_LOGS_DIR or cwd/logs>/ae/YYYY-MM-DD.jsonl.
#include "portus/log.hpp"

namespace aedilis::runtime {

inline constexpr const char* kVestigiumServiceCode = "ae";

struct ServiceLogs {
	portus::Logger app;		// info and above: what Node wrote with console.*
	portus::Logger http;	// Portus' own records, warn and above (Node writes no access log)
};

// The console and Vestigium sinks behind one writer thread. Throws std::invalid_argument when VESTIGIUM_LOGS_DIR
// is not valid UTF-8.
[[nodiscard]] portus::SinkList service_log_sinks();

// Both loggers write to the same sinks, so flushing app flushes both.
[[nodiscard]] ServiceLogs make_service_logs(const portus::SinkList& sinks);

}
