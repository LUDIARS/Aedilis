// The Google tokens that Cernere keeps (meet.md §4.3, §7.12).
#include "meet/google_tokens.hpp"

#include <atomic>
#include <future>
#include <string>
#include <utility>

#include "support/fake_google.hpp"
#include "support/google_token_vault.hpp"
#include "support/refusal.hpp"
#include "support/test.hpp"

namespace {

using aedilis::meet::GoogleTokens;
using aedilis::testing::FakeGoogle;
using aedilis::testing::fetch_answer;
using aedilis::testing::google_token;
using aedilis::testing::GoogleTokenVault;
using aedilis::testing::refusal_of;
using portus::Json;

struct Case {
	GoogleTokenVault vault;
	FakeGoogle google;
	GoogleTokens tokens{vault.function(), google.function(), "client", "client-secret"};

	// The host has a token that ended long ago.
	void give_old_token() {
		Json token = google_token("host@example.com", true);
		token.set("expiresAt", "2020-01-01T00:00:00.000Z");
		token.set("kept", "by Cernere");
		vault.tokens["host"] = std::move(token);
	}
	[[nodiscard]] std::string access_refusal() {
		return refusal_of([this] { return tokens.access_token("host"); });
	}
};

}

AEDILIS_TEST(an_address_counts_only_when_google_confirmed_it) {
	Case one;
	constexpr const char* kNoAccount = "409 Googleアカウントを確認してください";
	CHECK(!one.tokens.find_email("owner"));
	CHECK(refusal_of([&] { return one.tokens.email("owner"); }) == kNoAccount);
	one.vault.tokens["owner"] = google_token("owner@example.com");
	CHECK(one.tokens.email("owner") == "owner@example.com");
	for (const char* const key : {"emailVerified", "subject", "email"}) {
		Json token = google_token("owner@example.com");
		Json account = token.at("metadata");
		account.set(key, Json());
		token.set("metadata", account);
		one.vault.tokens["owner"] = token;
		CHECK(!one.tokens.find_email("owner"));
	}
}

AEDILIS_TEST(cernere_must_answer_about_tokens) {
	Case one;
	one.vault.is_down = true;
	CHECK(refusal_of([&] { return one.tokens.find_email("owner"); }) == "503 CrのGoogle連携情報を取得できません");
	CHECK(refusal_of([&] {
		one.tokens.store("owner", Json::object());
		return 0;
	}) == "503 CrにGoogle認可を保存できません");
}

AEDILIS_TEST(a_fresh_host_token_is_used_as_it_is) {
	Case one;
	one.vault.tokens["host"] = google_token("host@example.com", true);
	CHECK(one.tokens.access_token("host") == "secret-access");
	CHECK(one.google.calls.empty());
}

AEDILIS_TEST(an_old_host_token_is_refreshed_and_stored) {
	Case one;
	one.give_old_token();
	CHECK(one.tokens.access_token("host") == "private-access");
	CHECK(one.google.calls.size() == 1);
	CHECK(one.google.calls.front().name == "POST https://oauth2.googleapis.com/token");
	CHECK(one.google.calls.front().request.body
		== "grant_type=refresh_token&refresh_token=secret-refresh&client_id=client&client_secret=client-secret");
	const Json& stored = one.vault.tokens.at("host");
	CHECK(stored.at("accessToken").as_string() == "private-access");
	CHECK(stored.at("refreshToken").as_string() == "private-refresh");
	CHECK(stored.at("expiresAt").as_string() > "2026");
	CHECK(stored.at("kept").as_string() == "by Cernere");
	CHECK(stored.at("metadata").at("email").as_string() == "host@example.com");
	CHECK(one.tokens.access_token("host") == "private-access");	// the stored one
	CHECK(one.google.calls.size() == 1);
}

AEDILIS_TEST(a_refresh_keeps_the_refresh_token_google_did_not_replace) {
	Case one;
	one.give_old_token();
	one.google.token_answer = Json::object({{"access_token", "new"}, {"expires_in", 60}});
	CHECK(one.tokens.access_token("host") == "new");
	CHECK(one.vault.tokens.at("host").at("refreshToken").as_string() == "secret-refresh");
}

AEDILIS_TEST(a_host_token_that_cannot_be_used_is_refused) {
	Case one;
	constexpr const char* kNoHost = "409 管理アカウントのGoogle認可が必要です";
	CHECK(one.access_refusal() == kNoHost);
	one.vault.tokens["host"] = google_token("host@example.com");
	CHECK(one.access_refusal() == kNoHost);
	one.give_old_token();
	one.vault.tokens["host"].set("refreshToken", Json());
	CHECK(one.access_refusal() == "409 管理アカウントでGoogleを再認可してください");
	one.give_old_token();
	for (const Json& answer : {Json(), Json::object({{"access_token", "new"}}),
		Json::object({{"access_token", ""}, {"expires_in", 60}})}) {
		one.google.token_answer = answer;
		CHECK(one.access_refusal() == "503 Google認可の更新に失敗しました");
	}
	CHECK(one.vault.stored == 0);
}

AEDILIS_TEST(requests_at_the_same_time_share_one_refresh) {
	GoogleTokenVault vault;
	Json old = google_token("host@example.com", true);
	old.set("expiresAt", "");
	vault.tokens["host"] = std::move(old);
	std::promise<void> asked;
	std::promise<void> may_answer;
	std::atomic<int> refreshes = 0;
	GoogleTokens tokens(vault.function(), [&](const std::string&, const portus::FetchRequest&) {
		if (++refreshes == 1) asked.set_value();
		may_answer.get_future().wait();
		return fetch_answer(200, R"({"access_token":"new","expires_in":3600})");
	}, "client", "client-secret");

	auto first = std::async(std::launch::async, [&tokens] { return tokens.access_token("host"); });
	asked.get_future().wait();
	// The first refresh is under way until may_answer, so this one waits for it, or finds its result in Cernere.
	auto second = std::async(std::launch::async, [&tokens] { return tokens.access_token("host"); });
	may_answer.set_value();
	CHECK(first.get() == "new");
	CHECK(second.get() == "new");
	CHECK(refreshes == 1);
}
