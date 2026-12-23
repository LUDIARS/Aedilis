// Which Cernere tokens are accepted and what they say about the caller (auth.md §5.1, §7.2, §9.10-2).
#include "auth/token_verifier.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "portus/util.hpp"
#include "support/paseto_signer.hpp"
#include "support/test.hpp"

namespace {

using aedilis::auth::AuthIdentity;
using aedilis::auth::TokenVerifier;
using aedilis::testing::PasetoSigner;
using portus::Json;

constexpr std::int64_t kNow = 1'800'000'000'000;
constexpr std::int64_t kMinute = 60'000;
constexpr const char* kAudience = "https://ae.example";

// What Cernere puts into a user_for_project token.
Json claims_of(std::string_view user_id) {
	return Json::object({
		{"kind", "user_for_project"},
		{"sub", user_id},
		{"role", "staff"},
		{"displayName", "Alice"},
		{"projectKey", "aedilis"},
		{"aud", kAudience},
		{"iat", portus::iso_time(kNow - kMinute)},
		{"exp", portus::iso_time(kNow + kMinute)},
	});
}

Json with(std::string_view name, Json value) {
	Json claims = claims_of("alice");
	claims.set(std::string(name), std::move(value));
	return claims;
}

Json without(std::string_view name) {
	Json claims = Json::object();
	const Json complete = claims_of("alice");
	for (const auto& [key, value] : complete.members()) {
		if (key != name) claims.set(key, value);
	}
	return claims;
}

class VerifierUnderTest {
public:
	VerifierUnderTest() : keys_(std::make_shared<portus::PasetoKeyRing>()), verifier_(keys_, kAudience, {"admin"}) {
		// The matching key is not the first one.
		keys_->merge({{"old", PasetoSigner().public_key()}, {"current", signer.public_key()}});
	}

	[[nodiscard]] std::optional<AuthIdentity> verify(std::string_view token) const {
		return verifier_.verify(token, kNow);
	}
	[[nodiscard]] std::optional<AuthIdentity> accept(const Json& claims) const { return verify(signer.sign(claims)); }

	const PasetoSigner signer;

private:
	std::shared_ptr<portus::PasetoKeyRing> keys_;
	TokenVerifier verifier_;
};

}

AEDILIS_TEST(valid_token_gives_the_identity) {
	const VerifierUnderTest under_test;
	CHECK(under_test.accept(claims_of("alice"))
		== (AuthIdentity{"alice", "staff", "Alice", "aedilis", false}));
	CHECK(under_test.accept(claims_of("admin"))->is_admin);
}

AEDILIS_TEST(token_claims_that_do_not_match_are_refused) {
	const VerifierUnderTest under_test;
	CHECK(!under_test.accept(with("aud", "https://other.example")));
	CHECK(!under_test.accept(with("aud", "https://ae.example/")));
	CHECK(!under_test.accept(without("aud")));
	CHECK(!under_test.accept(with("exp", portus::iso_time(kNow - 1))));
	CHECK(!under_test.accept(with("exp", portus::iso_time(kNow))));
	CHECK(under_test.accept(with("exp", portus::iso_time(kNow + 1))));
	CHECK(!under_test.accept(with("iat", portus::iso_time(kNow + 1))));
	CHECK(under_test.accept(with("iat", portus::iso_time(kNow))));
	CHECK(!under_test.accept(with("nbf", portus::iso_time(kNow + 1))));
	CHECK(!under_test.accept(with("kind", "project")));
	CHECK(!under_test.accept(without("kind")));
	CHECK(!under_test.accept(without("sub")));
	CHECK(!under_test.accept(with("sub", "")));
}

AEDILIS_TEST(optional_claims_of_another_type_are_ignored) {
	const VerifierUnderTest under_test;
	CHECK(under_test.accept(with("role", 1))->role == "general");
	CHECK(under_test.accept(without("role"))->role == "general");
	CHECK(under_test.accept(with("role", ""))->role.empty());
	CHECK(!under_test.accept(with("displayName", Json()))->display_name);
	CHECK(!under_test.accept(with("displayName", 5))->display_name);
	CHECK(!under_test.accept(without("projectKey"))->project_key);
}

AEDILIS_TEST(tokens_not_signed_by_cernere_are_refused) {
	const VerifierUnderTest under_test;
	const std::string token = under_test.signer.sign(claims_of("alice"));
	CHECK(!under_test.verify(PasetoSigner().sign(claims_of("alice"))));
	std::string tampered = token;
	char& payload_character = tampered[std::string_view("v4.public.").size() + 4];
	payload_character = payload_character == 'A' ? 'B' : 'A';
	CHECK(!under_test.verify(tampered));
	CHECK(!under_test.verify("v4.local." + token.substr(std::string_view("v4.public.").size())));
	CHECK(!under_test.verify(token + ".YQ"));
	CHECK(!under_test.verify(token + ".YQ.YQ"));
	CHECK(!under_test.verify(""));
	CHECK(!under_test.verify("v4.public."));
	CHECK(!under_test.accept(Json::array()));
	CHECK(!under_test.verify(under_test.signer.sign_text("not json")));
}

AEDILIS_TEST(token_with_a_signed_footer_is_accepted) {
	const VerifierUnderTest under_test;
	// A final "." is a footer of length 0, which is what was signed.
	CHECK(under_test.verify(under_test.signer.sign(claims_of("alice")) + "."));
	CHECK(under_test.verify(under_test.signer.sign_text(claims_of("alice").dump(), R"({"kid":"current"})")));
}

AEDILIS_TEST(no_key_accepts_no_token) {
	const PasetoSigner signer;
	const TokenVerifier verifier(std::make_shared<portus::PasetoKeyRing>(), kAudience, {});
	CHECK(!verifier.verify(signer.sign(claims_of("alice")), kNow));
}
