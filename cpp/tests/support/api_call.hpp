#pragma once
// Requests to a group of routes without a server, as our own pages or GLab send them, and reading the replies.
#include <string>
#include <string_view>
#include <vector>

#include "portus/http.hpp"
#include "portus/json.hpp"
#include "portus/net.hpp"
#include "support/login.hpp"

namespace aedilis::testing {

inline constexpr const char* kPageOrigin = "https://ae.example";

struct ApiCall {
	std::string method = "GET";
	std::string path;				// after the path that the routes have in common
	std::string body = "{}";		// not sent with a GET or HEAD
	portus::HeaderList headers;		// these replace what our own pages send under the same name
	portus::FetchCancelFlag disconnected;	// set when the connection has ended; may be null
};

// The answer of the routes. base is the path they have in common. A path that no route has is a failed check.
[[nodiscard]] portus::Reply send_call(std::vector<portus::RouteDef> routes, std::string_view base,
	const ApiCall& call);

// The call with the groups of the user as GLab signs them for exactly this call. groups is an array of {kind, id,
// name} and representative.
[[nodiscard]] ApiCall with_signed_groups(ApiCall call, std::string_view base, const std::string& user_id,
	const portus::Json& groups);

// with_signed_groups and the token of the user, as GLab sends it without a delegation.
[[nodiscard]] ApiCall signed_by_glab(ApiCall call, std::string_view base, const std::string& user_id,
	const portus::Json& groups, const std::string& authorization);

// The call without this header.
[[nodiscard]] ApiCall without_header(ApiCall call, std::string_view name);

// Every value of the header, in order.
[[nodiscard]] std::vector<std::string> header_values(const portus::Reply& reply, std::string_view name);
// The Set-Cookie header for this cookie, or "".
[[nodiscard]] std::string set_cookie(const portus::Reply& reply, std::string_view cookie);
[[nodiscard]] portus::Json json_of(const portus::Reply& reply);
// The sentence of a refusal, or "".
[[nodiscard]] std::string error_of(const portus::Reply& reply);

}
