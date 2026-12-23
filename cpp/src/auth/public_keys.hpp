#pragma once
// Cernere's token signing keys: fetched at startup and every 6 hours (startAuth, auth.md §4.2).
#include <chrono>
#include <memory>
#include <string>

#include "http/http_call.hpp"
#include "portus/json.hpp"
#include "portus/log.hpp"
#include "portus/paseto.hpp"
#include "portus/paseto_refresh.hpp"

namespace aedilis::auth {

inline constexpr const char* kPublicKeyPath = "/.well-known/cernere-public-key";

struct PublicKeyPeriods {
	std::chrono::milliseconds refresh = std::chrono::hours(6);
	// While no key has been loaded, every login fails. Node waits for the next 6-hour refresh; this retries sooner
	// (auth.md §10.4-1).
	std::chrono::milliseconds retry_without_keys = std::chrono::seconds(60);
};

// GET <cernere_origin>/.well-known/cernere-public-key and return its JSON. Throws std::runtime_error
// "fetch failed: <status>" for a status other than 2xx, and what call and the JSON parser throw.
[[nodiscard]] portus::Json fetch_public_keys(const http::HttpCall& call, const std::string& cernere_origin,
	const portus::FetchCancelFlag& cancel);

// Keeps the key ring filled. Keys are added or replaced but never removed, as in Node: a failed refresh keeps the
// keys already loaded. Logs each refresh with Node's wording.
// loop and pool must outlive this object. fetch runs on a worker of pool.
class PublicKeyRefresh {
public:
	using Fetch = portus::PasetoKeyRefresher::Fetch;

	// ring must not be null.
	PublicKeyRefresh(portus::EventLoop& loop, portus::ThreadPool& pool, std::shared_ptr<portus::PasetoKeyRing> ring,
		Fetch fetch, portus::Logger log, PublicKeyPeriods periods = {});

	// Fetch now and then periodically. Returns at once.
	void start();
	// No refresh touches the ring or the log after this returns. Also done by the destructor.
	void stop();

private:
	void log_refresh(const portus::PasetoRefreshReport& report) const;

	std::shared_ptr<portus::PasetoKeyRing> ring_;
	portus::Logger log_;
	// Destroyed after regular_, whose report starts it.
	portus::PasetoKeyRefresher retry_;
	portus::PasetoKeyRefresher regular_;
};

}
