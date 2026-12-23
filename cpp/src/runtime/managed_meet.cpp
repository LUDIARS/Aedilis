#include "runtime/managed_meet.hpp"

#include <string>
#include <utility>

#include "portus/net.hpp"
#include "runtime/environment_names.hpp"

namespace aedilis::runtime {

std::shared_ptr<const meet::MeetServices> managed_meet_services(const Environment& env,
	std::string_view public_origin, std::shared_ptr<persistence::SqlSession> database, CernereServices& cernere,
	portus::Logger log) {
	return meet::make_meet_services({
		.database = std::move(database),
		.tokens = cernere.tokens(),
		.booking_context_secret = std::string(env.get(kEnvBookingContextSecret).value_or(std::string_view())),
		.config = meet::read_meet_config(env, public_origin),
		.ask_cernere = cernere.project_request(),
		.call_google = &portus::fetch,
		.log = std::move(log),
	});
}

}
