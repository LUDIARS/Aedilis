#include "meet/authorization_url.hpp"

#include <string_view>

#include "http/form_text.hpp"
#include "meet/google_scopes.hpp"
#include "portus/crypto.hpp"

namespace aedilis::meet {

std::string authorization_url(const AuthorizationRequest& request, GoogleRole role) {
	const bool is_organizer = role == GoogleRole::Organizer;
	std::string scopes(kAccountScopes);
	if (is_organizer) {
		for (const std::string_view scope : kSpaceScopes) scopes.append(" ").append(scope);
	}
	const std::string challenge = portus::base64url_encode(portus::sha256(request.verifier));
	return "https://accounts.google.com/o/oauth2/v2/auth?" + http::form_text({
		{"client_id", request.client_id},
		{"redirect_uri", request.redirect_uri},
		{"response_type", "code"},
		{"state", request.state},
		{"code_challenge_method", "S256"},
		{"code_challenge", challenge},
		{"scope", scopes},
		// A host's token has to be refreshed while they are away.
		{"access_type", is_organizer ? "offline" : "online"},
		{"prompt", is_organizer ? "consent select_account" : "select_account"},
	});
}

}
