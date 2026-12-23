#include "runtime/service_main.hpp"

#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include "checkin/attendance_notifier.hpp"
#include "facility/local_facility_source.hpp"
#include "runtime/cernere_services.hpp"
#include "runtime/env_bootstrap.hpp"
#include "runtime/environment.hpp"
#include "runtime/environment_names.hpp"
#include "runtime/http_server_options.hpp"
#include "runtime/http_service.hpp"
#include "runtime/managed_meet.hpp"
#include "runtime/meeting_runtime.hpp"
#include "runtime/process_environment.hpp"
#include "runtime/public_assets.hpp"
#include "runtime/runtime_database.hpp"
#include "runtime/service_routes.hpp"
#include "runtime/service_settings.hpp"
#include "runtime/startup_banner.hpp"

namespace aedilis::runtime {

void run_service(const ServiceLogs& logs) {
	const Environment env = capture_process_environment(kServiceEnvironmentNames);
	assert_required_env(env);
	assert_database_env(env);

	// Excubitor starts the service from the checkout root.
	const std::filesystem::path cwd = std::filesystem::current_path();
	const ServiceSettings settings = resolve_service_settings(env, cwd);

	RuntimeDatabase database(env.non_blank(kEnvDatabaseUrl).value_or(std::string_view()));
	const auto facilities = std::make_shared<const facility::LocalFacilitySource>(
		facility::load_local_facilities(settings.facilities_path, logs.app));
	CernereServices cernere(settings,
		std::string(env.non_blank(kEnvProjectClientSecret).value_or(std::string_view())), logs.app);
	checkin::AttendanceNotifier attendance_notifier(
		std::string(env.non_blank(kEnvMemoriaWebhookUrl).value_or(std::string_view())), logs.app);
	MeetingRuntime meetings(env, cwd, database.session(), facilities, cernere, logs.app);
	const RouteServices services{
		.database = database.session(),
		.tokens = cernere.tokens(),
		.facilities = facilities,
		.booking_context_secret = std::string(env.get(kEnvBookingContextSecret).value_or(std::string_view())),
		.notify_attendance =
			[&attendance_notifier](const checkin::AttendanceEvent& event) { attendance_notifier.notify(event); },
		.ask_cernere = cernere.project_request(),
		.ask_authority = cernere.authority_call(),
		.meetings = meetings.services(),
		.meet = managed_meet_services(env, meetings.services()->config.public_origin, database.session(), cernere,
			logs.app),
		.log = logs.app,
	};
	auto routes = service_routes(settings, services, cwd / kPublicDirectoryName);
	cernere.start();
	meetings.start();
	serve_until_stopped(
		service_http_options(std::move(routes), service_admission(services), logs.http, logs.app), settings.port,
		[&settings, &logs](int bound_port) {
			for (const std::string& line : startup_banner(settings, bound_port)) logs.app.info(line);
		});
	meetings.request_stop();
	cernere.stop();
	meetings.stop();
	// No request or background job is left; only now may the pool close.
	if (!database.close()) throw std::runtime_error(kShutdownFailedMessage);
}

}
