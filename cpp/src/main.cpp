// Aedilis service entry point. Excubitor starts it from the checkout root with the environment injected.
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <optional>
#include <string>

#include "persistence/db_error.hpp"
#include "runtime/service_log.hpp"
#include "runtime/service_main.hpp"

namespace {

// The messages name variables, files or the listen address, never a secret (StartupError, Portus). A database
// error adds its category and SQLSTATE.
std::string failure_line(const std::exception& error) {
	if (const auto* const database = dynamic_cast<const aedilis::persistence::DatabaseError*>(&error)) {
		return aedilis::persistence::describe(*database);
	}
	return error.what();
}

}

int main() {
	std::optional<aedilis::runtime::ServiceLogs> logs;
	try {
		logs = aedilis::runtime::make_service_logs(aedilis::runtime::service_log_sinks());
		portus::install_terminate_handler(logs->app);
		aedilis::runtime::run_service(*logs);
		logs->app.flush();
		return EXIT_SUCCESS;
	} catch (const std::exception& error) {
		if (logs) {
			logs->app.error(failure_line(error));
			logs->app.flush();
		} else {
			static_cast<void>(std::fprintf(stderr, "%s\n", error.what()));
		}
		return EXIT_FAILURE;
	}
}
