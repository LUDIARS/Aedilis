#include "cernere/authority_http.hpp"

#include <cstddef>

#include "http/external_json.hpp"
#include "portus/text.hpp"

namespace aedilis::cernere {

namespace {

constexpr std::size_t kMaxResponseBytes = 64 * 1024;
// Invalid UTF-8 becomes U+FFFD, so the decoded text can be longer than the body.
constexpr http::JsonLimits kResponseLimits{.max_bytes = 3 * kMaxResponseBytes, .max_values = 4096, .max_depth = 16};
// Node gives the project client's login no limit; the Composite SDK uses this one.
constexpr std::chrono::milliseconds kLoginTimeout{15000};

}

portus::FetchResponse post_json(const http::HttpCall& call, const std::string& origin,
	const AuthorityRequest& request) {
	portus::FetchRequest fetch;
	fetch.method = "POST";
	fetch.headers.emplace_back("content-type", "application/json");
	if (!request.bearer.empty()) fetch.headers.emplace_back("authorization", "Bearer " + request.bearer);
	fetch.body = request.body.dump();
	fetch.timeout_ms = static_cast<int>(request.timeout.count());
	fetch.max_response_bytes = kMaxResponseBytes;
	fetch.cancel = request.cancel;
	return call(origin + request.path, fetch);
}

portus::Json response_json(const portus::FetchResponse& response) {
	return http::parse_external_json(portus::utf8_decode_lossy(response.body), kResponseLimits);
}

portus::FetchResponse request_project_login(const http::HttpCall& call, const ProjectCredentials& credentials,
	const portus::FetchCancelFlag& cancel) {
	AuthorityRequest request;
	request.path = "/api/auth/login";
	request.body = portus::Json::object({
		{"grant_type", "project_credentials"},
		{"client_id", credentials.client_id},
		{"client_secret", credentials.client_secret},
	});
	request.timeout = kLoginTimeout;
	request.cancel = cancel;
	return post_json(call, credentials.origin, request);
}

}
