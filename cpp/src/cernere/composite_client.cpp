#include "cernere/composite_client.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <optional>
#include <utility>

#include "cernere/composite_error.hpp"

namespace aedilis::cernere {

namespace {

constexpr std::chrono::milliseconds kExchangeTimeout{15000};
constexpr std::chrono::milliseconds kServiceTimeout{10000};
constexpr std::size_t kMinVerifierLength = 43;
constexpr std::size_t kMaxVerifierLength = 128;

ProjectCredentials checked(ProjectCredentials credentials) {
	if (credentials.client_id.empty() || credentials.client_secret.empty()) {
		throw CompositeError("Composite project clientId, clientSecret and projectKey are required");
	}
	return credentials;
}

}

bool is_pkce_verifier(std::string_view text) noexcept {
	return text.size() >= kMinVerifierLength && text.size() <= kMaxVerifierLength
		&& std::ranges::all_of(text, [](char c) {
			return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_'
				|| c == '~' || c == '-';
		});
}

CompositeClient::CompositeClient(ProjectCredentials credentials, http::HttpCall call)
	: origin_(credentials.origin),
	  call_(std::move(call)),
	  cancelled_(std::make_shared<std::atomic<bool>>(false)),
	  credential_(checked(std::move(credentials)), call_, cancelled_) {}

ExchangeResult CompositeClient::exchange(const std::string& auth_code, const std::string& code_verifier) {
	if (!is_pkce_verifier(code_verifier)) throw CompositeError("PKCE verifier is required");
	AuthorityRequest request;
	request.path = "/api/auth/exchange";
	request.body = portus::Json::object({{"code", auth_code}, {"code_verifier", code_verifier}});
	request.timeout = kExchangeTimeout;
	const portus::Json value = response_json(post(std::move(request)));
	const portus::Json& project_token = value.at("projectToken");
	std::optional<CernereUser> user = read_user(value.at("user"));
	// A user's own access or refresh token must never reach a service, not even as null.
	if (project_token.as_string().empty() || value.find("accessToken") || value.find("refreshToken") || !user) {
		throw CompositeError("Invalid Cernere exchange response");
	}
	return {project_token.as_string(), std::move(*user)};
}

portus::Json CompositeClient::call_service(std::string_view action, const portus::Json& body) {
	AuthorityRequest request;
	request.path = "/api/auth/service/" + std::string(action);
	request.body = body;
	request.timeout = kServiceTimeout;
	return response_json(post(std::move(request)));
}

void CompositeClient::dispose() {
	cancelled_->store(true);
	credential_.dispose();
}

portus::FetchResponse CompositeClient::post(AuthorityRequest request) {
	request.bearer = credential_.get();
	request.cancel = cancelled_;
	portus::FetchResponse response = post_json(call_, origin_, request);
	if (response.ok()) return response;
	if (response.status == 401) credential_.discard(request.bearer);
	throw CompositeAuthorityError(response.status);
}

}
