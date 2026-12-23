#include "runtime/service_log.hpp"

#include <memory>
#include <utility>

#include "portus/vestigium.hpp"
#include "runtime/console_line_sink.hpp"

namespace aedilis::runtime {

portus::SinkList service_log_sinks() {
	portus::VestigiumSinkOptions vestigium;
	vestigium.service_code = kVestigiumServiceCode;
	portus::SinkList targets;
	targets.push_back(std::make_shared<ConsoleLineSink>());
	targets.push_back(std::make_shared<portus::VestigiumSink>(std::move(vestigium)));
	portus::SinkList sinks;
	sinks.push_back(std::make_shared<portus::AsyncSink>(std::move(targets)));
	return sinks;
}

ServiceLogs make_service_logs(const portus::SinkList& sinks) {
	return {
		portus::Logger("aedilis", portus::LogLevel::Info, sinks),
		portus::Logger("aedilis.http", portus::LogLevel::Warn, sinks),
	};
}

}
