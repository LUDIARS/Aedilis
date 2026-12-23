// Google's page (meet.md §4.4).
#include "meet/authorization_url.hpp"

#include <string>

#include "support/test.hpp"

namespace {

using namespace aedilis::meet;

const AuthorizationRequest kRequest{"client", "https://ae.example/api/meet/oauth/callback", "the-state",
	"dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk"};

// The challenge of the verifier in RFC 7636, appendix B.
const std::string kCommon = "https://accounts.google.com/o/oauth2/v2/auth?client_id=client"
	"&redirect_uri=https%3A%2F%2Fae.example%2Fapi%2Fmeet%2Foauth%2Fcallback&response_type=code&state=the-state"
	"&code_challenge_method=S256&code_challenge=E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM";

}

AEDILIS_TEST(a_creator_is_only_asked_who_they_are) {
	CHECK(authorization_url(kRequest, GoogleRole::Creator)
		== kCommon + "&scope=openid+email&access_type=online&prompt=select_account");
}

AEDILIS_TEST(an_organizer_is_asked_for_spaces_and_for_later) {
	CHECK(authorization_url(kRequest, GoogleRole::Organizer) == kCommon + "&scope=openid+email"
		"+https%3A%2F%2Fwww.googleapis.com%2Fauth%2Fmeetings.space.created"
		"+https%3A%2F%2Fwww.googleapis.com%2Fauth%2Fmeetings.space.settings"
		"&access_type=offline&prompt=consent+select_account");
}
