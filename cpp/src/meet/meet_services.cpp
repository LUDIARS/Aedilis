#include "meet/meet_services.hpp"

#include <utility>

#include "meet/meet_api.hpp"

namespace aedilis::meet {

std::shared_ptr<const MeetServices> make_meet_services(MeetSetup setup) {
	const auto google_tokens = std::make_shared<GoogleTokens>(std::move(setup.ask_cernere), setup.call_google,
		setup.config.client_id, setup.config.client_secret);
	auto services = std::make_shared<MeetServices>(MeetServices{
		.database = setup.database,
		.tokens = std::move(setup.tokens),
		.booking_context_secret = std::move(setup.booking_context_secret),
		.config = setup.config,
		.google_tokens = google_tokens,
		.log = std::move(setup.log),
	});
	// Set after make_shared, not in the initializer: clang's analyzer loses a shared_ptr made in an aggregate
	// temporary that is then moved, and reports it as leaked (cplusplus.NewDeleteLeaks).
	services->oauth = std::make_shared<const MeetOAuth>(setup.database, setup.config, google_tokens, setup.call_google);
	services->spaces = std::make_shared<SpaceProvisioner>(setup.database, google_tokens, MeetApi(setup.call_google));
	return services;
}

}
