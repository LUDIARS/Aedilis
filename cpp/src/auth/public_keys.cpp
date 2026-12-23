#include "auth/public_keys.hpp"

#include <cstddef>
#include <stdexcept>
#include <utility>

#include "http/external_json.hpp"
#include "portus/text.hpp"

namespace aedilis::auth {

namespace {

constexpr int kFetchTimeoutMs = 10000;
constexpr std::size_t kMaxResponseBytes = 64 * 1024;
constexpr http::JsonLimits kKeySetLimits{.max_bytes = 3 * kMaxResponseBytes, .max_values = 4096, .max_depth = 16};

}

portus::Json fetch_public_keys(const http::HttpCall& call, const std::string& cernere_origin,
	const portus::FetchCancelFlag& cancel) {
	portus::FetchRequest request;
	request.timeout_ms = kFetchTimeoutMs;
	request.max_response_bytes = kMaxResponseBytes;
	request.cancel = cancel;
	const portus::FetchResponse response = call(cernere_origin + kPublicKeyPath, request);
	if (!response.ok()) throw std::runtime_error("fetch failed: " + std::to_string(response.status));
	return http::parse_external_json(portus::utf8_decode_lossy(response.body), kKeySetLimits);
}

PublicKeyRefresh::PublicKeyRefresh(portus::EventLoop& loop, portus::ThreadPool& pool,
	std::shared_ptr<portus::PasetoKeyRing> ring, Fetch fetch, portus::Logger log, PublicKeyPeriods periods)
	: ring_(std::move(ring)),
	  log_(std::move(log)),
	  retry_(loop, pool, *ring_, fetch, periods.retry_without_keys,
		  [this](const portus::PasetoRefreshReport& report) {
			  log_refresh(report);
			  // Keys are never removed, so one key ends the retries for good. Last use of this object: another
			  // thread may be in stop() already.
			  if (report.total > 0) retry_.stop();
		  }),
	  regular_(loop, pool, *ring_, std::move(fetch), periods.refresh, [this](const portus::PasetoRefreshReport& report) {
		  log_refresh(report);
		  if (report.total == 0) retry_.start();
	  }) {}

void PublicKeyRefresh::start() {
	regular_.start();
}

void PublicKeyRefresh::stop() {
	regular_.stop();
	retry_.stop();
}

void PublicKeyRefresh::log_refresh(const portus::PasetoRefreshReport& report) const {
	for (const portus::PasetoSkippedKey& key : report.skipped) {
		log_.warn("[auth] skipped kid=" + key.kid + " (length=" + std::to_string(key.decoded_length) + ")");
	}
	const std::string total = std::to_string(report.total);
	if (!report.ok) {
		log_.warn("[auth] refresh failed: " + report.error + " (cache=" + total + ")");
		return;
	}
	const std::size_t accepted = report.merged.added + report.merged.replaced;
	log_.info("[auth] public keys refreshed: +" + std::to_string(accepted) + " total=" + total);
}

}
