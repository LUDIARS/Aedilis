#pragma once
// JSON over HTTP to Cernere, shared by the Composite client and the project client (auth.md §4.3–§4.4).
// Redirects are never followed and no call is retried.
#include <chrono>
#include <string>

#include "http/http_call.hpp"
#include "portus/json.hpp"
#include "portus/net.hpp"

namespace aedilis::cernere {

// Aedilis' project in Cernere.
inline constexpr const char* kProjectKey = "aedilis";

// What Aedilis signs in to Cernere with. Excubitor issues a new pair for every start. client_secret must never
// reach a log, a response or an exception message.
struct ProjectCredentials {
	std::string origin;	// Cernere's origin without a trailing slash
	std::string client_id;
	std::string client_secret;
};

struct AuthorityRequest {
	std::string path;			// starts with "/"
	portus::Json body;
	std::string bearer;			// empty sends no Authorization header
	std::chrono::milliseconds timeout{0};
	portus::FetchCancelFlag cancel;
};

// POST body as JSON to origin + path. Throws what call throws; a status other than 2xx is returned.
[[nodiscard]] portus::FetchResponse post_json(const http::HttpCall& call, const std::string& origin,
	const AuthorityRequest& request);

// The response body as JSON. Throws portus::JsonError.
[[nodiscard]] portus::Json response_json(const portus::FetchResponse& response);

// POST /api/auth/login with the project_credentials grant.
[[nodiscard]] portus::FetchResponse request_project_login(const http::HttpCall& call,
	const ProjectCredentials& credentials, const portus::FetchCancelFlag& cancel);

}
