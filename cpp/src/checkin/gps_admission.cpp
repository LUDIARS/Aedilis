#include "checkin/gps_admission.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <utility>

#include "auth/authenticated_route.hpp"
#include "checkin/gps_refusal.hpp"
#include "checkin/sliding_window_limiter.hpp"
#include "portus/util.hpp"

namespace aedilis::checkin {

namespace {

constexpr std::size_t kMaxAttempts = 5;
constexpr std::int64_t kAttemptWindowMs = 60'000;

}

http::Admission gps_admission(std::shared_ptr<const auth::TokenVerifier> tokens) {
	auto limiter = std::make_shared<SlidingWindowLimiter>(kMaxAttempts, kAttemptWindowMs);
	return [tokens = std::move(tokens), limiter = std::move(limiter)](
		portus::RequestContext& ctx) -> std::optional<portus::Reply> {
		if (!ctx.route || ctx.route->path != kGpsCheckinPath) return std::nullopt;
		const std::expected<auth::AuthIdentity, portus::Reply> caller = auth::authenticate(ctx.headers, *tokens);
		if (!caller) return caller.error();
		if (!limiter->try_consume(caller->user_id, portus::now_ms())) return gps_refusal_reply(GpsRefusal::RateLimited);
		return std::nullopt;
	};
}

}
