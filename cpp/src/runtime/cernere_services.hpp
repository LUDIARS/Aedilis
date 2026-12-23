#pragma once
// Aedilis' connections to Cernere: the token keys and the project connection, which background work keeps up
// (startAuth and createCernereProjectClient in server/index.ts), and the Composite authority, which is asked for
// each login and each guarded operation. The background work has its own loop and workers, so a slow Cernere does not
// hold up requests that do not need it.
#include <atomic>
#include <memory>
#include <string>

#include "auth/public_keys.hpp"
#include "auth/token_verifier.hpp"
#include "cernere/composite_client.hpp"
#include "cernere/composite_metadata.hpp"
#include "cernere/project_client.hpp"
#include "cernere/project_requests.hpp"
#include "portus/event_loop.hpp"
#include "portus/log.hpp"
#include "portus/thread_pool.hpp"
#include "runtime/service_settings.hpp"

namespace aedilis::runtime {

class CernereServices {
public:
	// client_secret is CERNERE_PROJECT_CLIENT_SECRET. Nothing is contacted before start().
	CernereServices(const ServiceSettings& settings, std::string client_secret, portus::Logger log);
	~CernereServices();	// stop()
	CernereServices(const CernereServices&) = delete;
	CernereServices& operator=(const CernereServices&) = delete;

	// Fetch the keys and connect in the background. Cernere being down is logged and retried; until the first key
	// arrives every token is refused.
	void start();

	// Call after the HTTP server has stopped: requests in progress may still need Cernere.
	void stop();

	// Verifies with the keys loaded so far. Stays valid after this object is gone.
	[[nodiscard]] const std::shared_ptr<const auth::TokenVerifier>& tokens() const noexcept { return tokens_; }

	// Asks Cernere over the project connection. Call it only while this object exists.
	[[nodiscard]] cernere::ProjectRequest project_request();

	// Logins and permits. Valid after this object is gone, but refuses every call after stop().
	[[nodiscard]] const std::shared_ptr<cernere::CompositeClient>& composite() const noexcept { return composite_; }

	// Asks the Composite authority about a login or a delegation. Valid as long as composite().
	[[nodiscard]] cernere::AuthorityCall authority_call() const;

private:
	std::shared_ptr<std::atomic<bool>> cancelled_;
	std::shared_ptr<portus::PasetoKeyRing> keys_;
	std::shared_ptr<const auth::TokenVerifier> tokens_;
	std::shared_ptr<cernere::CompositeClient> composite_;
	// The workers finish before the loop they report to stops.
	portus::LoopThread loop_;
	portus::ThreadPool workers_;
	auth::PublicKeyRefresh key_refresh_;
	cernere::ProjectClient project_;
};

}
