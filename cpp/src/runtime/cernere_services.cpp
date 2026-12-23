#include "runtime/cernere_services.hpp"

#include <cstddef>
#include <string_view>
#include <utility>

namespace aedilis::runtime {

namespace {

// One for the key refresh and one for the project sign-in; both block on Cernere.
constexpr std::size_t kCernereWorkers = 2;

}

CernereServices::CernereServices(const ServiceSettings& settings, std::string client_secret, portus::Logger log)
	: cancelled_(std::make_shared<std::atomic<bool>>(false)),
	  keys_(std::make_shared<portus::PasetoKeyRing>()),
	  tokens_(std::make_shared<const auth::TokenVerifier>(keys_, settings.audience, settings.admin_ids)),
	  composite_(std::make_shared<cernere::CompositeClient>(
		  cernere::ProjectCredentials{settings.cernere_origin, settings.cernere_client_id, client_secret})),
	  workers_(kCernereWorkers),
	  key_refresh_(loop_.loop(), workers_, keys_,
		  [origin = settings.cernere_origin, cancel = portus::FetchCancelFlag(cancelled_)] {
			  return auth::fetch_public_keys(&portus::fetch, origin, cancel);
		  },
		  log),
	  project_(loop_.loop(), workers_,
		  cernere::ProjectCredentials{settings.cernere_origin, settings.cernere_client_id, std::move(client_secret)},
		  log) {}

CernereServices::~CernereServices() {
	stop();
}

cernere::ProjectRequest CernereServices::project_request() {
	return [this](std::string_view module, std::string_view action, const portus::Json& payload) {
		return project_.request(module, action, payload);
	};
}

cernere::AuthorityCall CernereServices::authority_call() const {
	return [composite = composite_](std::string_view action, const portus::Json& body) {
		return composite->call_service(action, body);
	};
}

void CernereServices::start() {
	key_refresh_.start();
	project_.start();
}

void CernereServices::stop() {
	cancelled_->store(true);
	composite_->dispose();
	project_.close();
	key_refresh_.stop();
}

}
