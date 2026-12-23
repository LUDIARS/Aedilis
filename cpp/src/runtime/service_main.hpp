#pragma once
// The service from environment check to graceful stop (runtime.md §2.1).
#include "runtime/service_log.hpp"

namespace aedilis::runtime {

inline constexpr const char* kShutdownFailedMessage = "[aedilis] shutdown cleanup failed";

// Check the environment, open and verify the database, build the routes, listen, and return after a stop signal
// has been handled and the database has closed. Nothing listens before the environment and database checks have
// passed. Throws StartupError for a configuration problem, kShutdownFailedMessage when the stop could not close
// everything, and std::exception for any other failure; the messages carry no environment values other than file
// names and the listen address.
void run_service(const ServiceLogs& logs);

}
