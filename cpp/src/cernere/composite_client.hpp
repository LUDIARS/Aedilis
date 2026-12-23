#pragma once
// The Composite authority over HTTP: the PKCE code exchange and the service actions (auth.md §4.4 E5, E6).
// Port of @ludiars/cernere-composite, see composite_error.hpp. getLoginUrl, delegate and identity-* have no
// caller in Aedilis and are not ported.
#include <atomic>
#include <memory>
#include <string>
#include <string_view>

#include "cernere/authority_http.hpp"
#include "cernere/composite_credential.hpp"
#include "cernere/composite_metadata.hpp"

namespace aedilis::cernere {

// /^[A-Za-z0-9._~-]{43,128}$/ (RFC 7636): what the exchange accepts as a code verifier.
[[nodiscard]] bool is_pkce_verifier(std::string_view text) noexcept;

struct ExchangeResult {
	std::string project_token;	// signed by Cernere; only passed on to bind, never verified here
	CernereUser user;
};

// Thread-safety: thread-safe. Every call blocks, so use it from worker threads. No call is ever repeated: an
// exchange code or a permit may already have been consumed.
class CompositeClient {
public:
	// Throws CompositeError when a credential is empty.
	explicit CompositeClient(ProjectCredentials credentials, http::HttpCall call = &portus::fetch);

	// POST /api/auth/exchange. Throws CompositeError "PKCE verifier is required" before any request when
	// code_verifier does not match /^[A-Za-z0-9._~-]{43,128}$/; CompositeAuthorityError for a status other than
	// 2xx; CompositeError "Invalid Cernere exchange response"; portus::FetchError; portus::JsonError.
	[[nodiscard]] ExchangeResult exchange(const std::string& auth_code, const std::string& code_verifier);

	// POST /api/auth/service/<action>, see AuthorityCall.
	[[nodiscard]] portus::Json call_service(std::string_view action, const portus::Json& body);

	// End running requests and refuse later ones.
	void dispose();

private:
	[[nodiscard]] portus::FetchResponse post(AuthorityRequest request);

	const std::string origin_;
	const http::HttpCall call_;
	const std::shared_ptr<std::atomic<bool>> cancelled_;
	CompositeCredential credential_;
};

}
