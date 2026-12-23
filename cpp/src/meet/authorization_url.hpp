#pragma once
// The page of Google where somebody agrees to connect their account (meet.md §4.4).
#include <string>

#include "meet/authorization_target.hpp"

namespace aedilis::meet {

struct AuthorizationRequest {
	std::string client_id;
	std::string redirect_uri;
	std::string state;
	std::string verifier;	// of PKCE; only its digest is in the address
};

[[nodiscard]] std::string authorization_url(const AuthorizationRequest& request, GoogleRole role);

}
