#include "support/api_call.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>

#include "booking_access/booking_context.hpp"
#include "portus/crypto.hpp"
#include "portus/util.hpp"
#include "support/booking_assertion.hpp"
#include "support/test.hpp"

namespace aedilis::testing {

namespace {

bool is_reading(const ApiCall& call) {
	return call.method == "GET" || call.method == "HEAD";
}

bool names(const ApiCall& call, std::string_view header) {
	return std::ranges::any_of(call.headers,
		[header](const auto& item) { return portus::to_lower(item.first) == header; });
}

portus::RequestContext request_of(std::string_view base, const ApiCall& call) {
	portus::RequestContext ctx;
	ctx.method = call.method;
	ctx.target = std::string(base) + call.path;
	ctx.path = ctx.target.substr(0, ctx.target.find('?'));
	ctx.remote_addr = "127.0.0.1";
	if (!is_reading(call)) {
		ctx.body = call.body;
		if (!names(call, "origin")) ctx.headers.add("origin", kPageOrigin);
		if (!names(call, "content-type")) ctx.headers.add("content-type", "application/json");
	}
	for (const auto& [name, value] : call.headers) ctx.headers.add(name, value);
	ctx.disconnected = call.disconnected;
	return ctx;
}

portus::RouterOptions strict_routes() {
	portus::RouterOptions options;
	options.strict_paths = true;
	options.head_uses_get = true;
	return options;
}

}

portus::Reply send_call(std::vector<portus::RouteDef> routes, std::string_view base, const ApiCall& call) {
	portus::RequestContext ctx = request_of(base, call);
	const portus::Router router(std::move(routes), strict_routes());
	const std::optional<portus::RouteMatch> match = router.match(ctx.method, ctx.target);
	if (!match) {
		report_failure(__FILE__, __LINE__, "no route for " + ctx.method + " " + ctx.target);
		return portus::Reply(404);
	}
	ctx.params = match->params;
	return match->def->handler(ctx);
}

ApiCall with_signed_groups(ApiCall call, std::string_view base, const std::string& user_id,
	const portus::Json& groups) {
	constexpr std::int64_t kLifetimeMs = 20'000;
	portus::Json statement = booking_statement();
	statement.set("userId", user_id);
	statement.set("groups", groups);
	statement.set("method", call.method);
	statement.set("path", std::string(base) + call.path);
	statement.set("bodyHash", portus::hex(portus::sha256(is_reading(call) ? std::string() : call.body)));
	statement.set("expiresAt", portus::now_ms() + kLifetimeMs);
	call.headers.emplace_back(booking_access::kBookingContextHeader, sign_booking_statement(statement));
	return call;
}

ApiCall signed_by_glab(ApiCall call, std::string_view base, const std::string& user_id, const portus::Json& groups,
	const std::string& authorization) {
	call.headers.emplace_back("authorization", authorization);
	return with_signed_groups(std::move(call), base, user_id, groups);
}

ApiCall without_header(ApiCall call, std::string_view name) {
	std::erase_if(call.headers, [name](const auto& item) { return portus::to_lower(item.first) == name; });
	return call;
}

std::vector<std::string> header_values(const portus::Reply& reply, std::string_view name) {
	std::vector<std::string> values;
	for (const auto& [key, value] : reply.headers) {
		if (key == name) values.push_back(value);
	}
	return values;
}

std::string set_cookie(const portus::Reply& reply, std::string_view cookie) {
	for (const std::string& header : header_values(reply, "Set-Cookie")) {
		if (header.starts_with(std::string(cookie) + "=")) return header;
	}
	return "";
}

portus::Json json_of(const portus::Reply& reply) {
	return portus::Json::parse(reply.body);
}

std::string error_of(const portus::Reply& reply) {
	return json_of(reply).at("error").as_string();
}

}
