#include "checkin/gateway_auth.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "checkin/gateway_token.hpp"
#include "http/header_text.hpp"
#include "http/node_reply.hpp"

namespace aedilis::checkin {

namespace {

std::optional<Gateway> sender_of(persistence::SqlSession& database, const portus::Headers& headers) {
	const std::optional<std::string> header = http::header_value(headers, "authorization");
	const std::optional<std::string_view> token = header ? gateway_token_from(*header) : std::nullopt;
	if (!token) return std::nullopt;
	return find_gateway_by_token_hash(database, hash_gateway_token(*token));
}

}

portus::Handler require_gateway(std::shared_ptr<persistence::SqlSession> database, GatewayHandler next) {
	return [database = std::move(database), next = std::move(next)](portus::RequestContext& ctx) -> portus::Reply {
		const std::optional<Gateway> sender = sender_of(*database, ctx.headers);
		if (!sender) return http::error_reply(401, "unauthorized", "GATEWAY_TOKEN_REQUIRED");
		return next(ctx, *sender);
	};
}

}
