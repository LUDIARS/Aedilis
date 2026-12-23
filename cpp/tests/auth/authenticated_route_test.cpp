// The login and administrator gates, and GET /api/me behind them (auth.md §2.1, §2.3, §9.10-3).
#include "auth/authenticated_route.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "auth/me_route.hpp"
#include "auth/request_token.hpp"
#include "persistence/database.hpp"
#include "portus/util.hpp"
#include "runtime/admin_ids.hpp"
#include "support/fake_database.hpp"
#include "support/paseto_signer.hpp"
#include "support/test.hpp"

namespace {

using aedilis::auth::AuthIdentity;
using aedilis::auth::TokenVerifier;
using portus::Json;

constexpr const char* kAudience = "https://ae.example";

// Signs tokens that are valid now, and the verifier that accepts them.
class Login {
public:
	Login() {
		auto keys = std::make_shared<portus::PasetoKeyRing>();
		keys->merge({{"current", signer_.public_key()}});
		verifier = std::make_shared<const TokenVerifier>(std::move(keys), kAudience,
			aedilis::runtime::parse_admin_ids(" a , ,b"));
	}

	[[nodiscard]] portus::RequestContext request(const std::string& user_id, Json display_name = Json()) const {
		constexpr std::int64_t kHour = 3'600'000;
		const std::int64_t now = portus::now_ms();
		portus::RequestContext ctx;
		ctx.headers.add("authorization", "Bearer " + signer_.sign(Json::object({
			{"kind", "user_for_project"},
			{"sub", user_id},
			{"displayName", std::move(display_name)},
			{"aud", kAudience},
			{"iat", portus::iso_time(now - kHour)},
			{"exp", portus::iso_time(now + kHour)},
		})));
		return ctx;
	}

	std::shared_ptr<const TokenVerifier> verifier;

private:
	aedilis::testing::PasetoSigner signer_;
};

portus::RequestContext with_cookie(const char* cookie) {
	portus::RequestContext ctx;
	ctx.headers.add("cookie", cookie);
	return ctx;
}

portus::Reply answer_user_id(portus::RequestContext&, const AuthIdentity& caller) {
	return portus::Reply(200, caller.user_id);
}

}

AEDILIS_TEST(login_gate_passes_the_caller_on) {
	const Login login;
	const portus::Handler handler = aedilis::auth::require_auth(login.verifier, &answer_user_id);
	portus::RequestContext valid = login.request("alice");
	CHECK(handler(valid).body == "alice");
	portus::RequestContext anonymous;
	CHECK(handler(anonymous).status == 401);
	CHECK(handler(anonymous).body == R"({"error":"unauthorized"})");
	portus::RequestContext unknown = with_cookie("cernere_token=v4.public.legacy");
	CHECK(handler(unknown).status == 401);
	CHECK(handler(unknown).body == R"({"error":"invalid_token"})");
}

AEDILIS_TEST(broken_token_cookie_is_an_error_only_where_a_login_is_required) {
	const Login login;
	portus::RequestContext broken = with_cookie("cernere_token=%E0%A4%A");
	CHECK(!aedilis::auth::optional_identity(broken.headers, *login.verifier));
	bool thrown = false;
	try {
		static_cast<void>(aedilis::auth::require_auth(login.verifier, &answer_user_id)(broken));
	} catch (const aedilis::auth::MalformedTokenCookie&) {
		thrown = true;
	}
	CHECK(thrown);
}

AEDILIS_TEST(optional_login_gives_the_caller_or_nobody) {
	const Login login;
	CHECK(aedilis::auth::optional_identity(login.request("alice").headers, *login.verifier)->user_id == "alice");
	CHECK(!aedilis::auth::optional_identity(portus::Headers(), *login.verifier));
	CHECK(!aedilis::auth::optional_identity(with_cookie("cernere_token=x").headers, *login.verifier));
}

AEDILIS_TEST(admin_gate_accepts_only_the_configured_users) {
	const Login login;
	const portus::Handler handler =
		aedilis::auth::require_auth(login.verifier, aedilis::auth::require_admin(&answer_user_id));
	for (const char* const user_id : {"a", "b"}) {
		portus::RequestContext admin = login.request(user_id);
		CHECK(handler(admin).body == user_id);
	}
	portus::RequestContext other = login.request("c");
	CHECK(handler(other).status == 403);
	CHECK(handler(other).body == R"({"error":"admin_required"})");
}

AEDILIS_TEST(me_answers_the_identity_and_stores_the_display_name) {
	const Login login;
	std::vector<std::string> stored;
	const auto pool = std::make_shared<aedilis::testing::FakePool>(
		[&stored](const portus::DbQuery& query, portus::DbResult& result) {
			if (!query.sql.contains("user_display_cache")) return;
			stored = {std::string(query.params[0].value_or("")), std::string(query.params[1].value_or(""))};
			result.set_affected_rows(1);
		});
	const portus::RouteDef route =
		aedilis::auth::me_route(login.verifier, std::make_shared<aedilis::persistence::Database>(pool));
	portus::RequestContext named = login.request("a", "Alice");
	const portus::Reply reply = route.handler(named);
	CHECK(reply.status == 200);
	CHECK(reply.body == R"({"userId":"a","displayName":"Alice","role":"general","isAdmin":true})");
	CHECK(stored == std::vector<std::string>({"a", "Alice"}));
}

AEDILIS_TEST(me_without_a_display_name_does_not_touch_the_database) {
	const Login login;
	const auto pool = std::make_shared<aedilis::testing::FakePool>();
	const portus::RouteDef route =
		aedilis::auth::me_route(login.verifier, std::make_shared<aedilis::persistence::Database>(pool));
	portus::RequestContext unnamed = login.request("c");
	CHECK(route.handler(unnamed).body == R"({"userId":"c","displayName":null,"role":"general","isAdmin":false})");
	portus::RequestContext blank = login.request("c", "");
	CHECK(route.handler(blank).body == R"({"userId":"c","displayName":"","role":"general","isAdmin":false})");
	CHECK(pool->log().empty());
}
