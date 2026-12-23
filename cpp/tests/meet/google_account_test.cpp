// Whose account came back with the code (meet.md §2.4.1, §7.8).
#include "meet/google_account.hpp"

#include <string>
#include <utility>

#include "meetings/meeting_refusal.hpp"
#include "support/fake_google.hpp"
#include "support/refusal.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::meet;
using aedilis::testing::FakeGoogle;
using aedilis::testing::refusal_of;
using portus::Json;

const MeetConfig kConfig{.client_id = "client", .client_secret = "s&cret", .public_origin = "https://ae.example",
	.glab_redirect_uris = {}};
const AuthorizationCode kCode{"4/code", "verifier", "https://ae.example/cb"};

GoogleAccount redeem(FakeGoogle& google) {
	return redeem_code(google.function(), kConfig, kCode, MeetOperation{});
}

// What becomes of the code when one member of Google's answer is another.
std::string refusal_with(Json FakeGoogle::*answer, const char* key, Json value) {
	FakeGoogle google;
	(google.*answer).set(key, std::move(value));
	return refusal_of([&google] { return redeem(google); });
}

}

AEDILIS_TEST(a_code_becomes_an_account) {
	FakeGoogle google;
	const GoogleAccount account = redeem(google);
	CHECK(account.access_token == "private-access");
	CHECK(account.refresh_token == "private-refresh");
	CHECK(account.subject == "google-sub");
	CHECK(account.email == "owner@example.com");
	CHECK(account.can_host_spaces());
	CHECK(google.calls.size() == 2);
	const portus::FetchRequest& exchange = google.calls.front().request;
	CHECK(exchange.headers.front()
		== portus::HeaderList::value_type("content-type", "application/x-www-form-urlencoded;charset=UTF-8"));
	CHECK(exchange.body == "grant_type=authorization_code&code=4%2Fcode&code_verifier=verifier&client_id=client"
		"&client_secret=s%26cret&redirect_uri=https%3A%2F%2Fae.example%2Fcb");
	CHECK(google.calls.back().request.headers.front()
		== portus::HeaderList::value_type("authorization", "Bearer private-access"));
}

AEDILIS_TEST(only_an_organization_account_with_both_scopes_hosts) {
	GoogleAccount account;
	account.is_workspace = true;
	account.scope = "https://www.googleapis.com/auth/meetings.space.settings openid "
		"https://www.googleapis.com/auth/meetings.space.created";
	CHECK(account.can_host_spaces());
	account.is_workspace = false;
	CHECK(!account.can_host_spaces());
	account.is_workspace = true;
	for (const char* const scope : {"", "openid email", "https://www.googleapis.com/auth/meetings.space.created",
		"https://www.googleapis.com/auth/meetings.space.created.more "
		"https://www.googleapis.com/auth/meetings.space.settings"}) {
		account.scope = scope;
		CHECK(!account.can_host_spaces());
	}
}

AEDILIS_TEST(an_unusable_answer_is_refused) {
	constexpr const char* kBadExchange = "503 Googleの認可応答が不正です";
	CHECK(refusal_with(&FakeGoogle::token_answer, "access_token", "") == kBadExchange);
	CHECK(refusal_with(&FakeGoogle::token_answer, "expires_in", "3600") == kBadExchange);
	CHECK(refusal_with(&FakeGoogle::token_answer, "expires_in", 0) == kBadExchange);
	constexpr const char* kUnconfirmed = "403 確認済みのGoogleメールアドレスが必要です";
	CHECK(refusal_with(&FakeGoogle::account, "sub", "") == kUnconfirmed);
	CHECK(refusal_with(&FakeGoogle::account, "email", Json()) == kUnconfirmed);
	CHECK(refusal_with(&FakeGoogle::account, "email_verified", false) == kUnconfirmed);
	CHECK(refusal_with(&FakeGoogle::account, "email_verified", "true") == kUnconfirmed);
}

AEDILIS_TEST(a_code_is_not_redeemed_for_an_ended_request) {
	FakeGoogle google;
	MeetOperation operation;
	operation.assert_current = [] { throw aedilis::meetings::MeetingRefusal(403, "revoked"); };
	CHECK(refusal_of([&] { return redeem_code(google.function(), kConfig, kCode, operation); }) == "403 revoked");
	CHECK(google.calls.empty());
}
