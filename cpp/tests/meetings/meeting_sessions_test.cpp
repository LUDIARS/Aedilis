// The logins of the meeting pages (test/meeting-scoped-sessions.test.ts; meetings-session.md §9.1). What another
// request does while Cernere is being asked runs inside the fake authority here, so every order is certain.
#include "meetings/meeting_sessions.hpp"

#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "cernere/composite_error.hpp"
#include "portus/util.hpp"
#include "support/fake_authority.hpp"
#include "support/refusal.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::meetings;
using aedilis::testing::FakeAuthority;
using aedilis::testing::refusal_of;
using portus::Json;
using Steps = std::vector<std::string>;
using Risk = aedilis::cernere::ServiceOperationRisk;

constexpr const char* kLogInAgain = "403 ログインをやり直してください";
constexpr const char* kExpired = "401 ログインが失効しました";
const std::string kVerifier(43, 'v');

const aedilis::cernere::ServiceOperation kUpdate{
	.action = "meetings.update",
	.resource = "/api/meetings/one",
	.body = R"({"revision":1})",
	.request_id = "request-one",
};

class LoginUnderTest {
public:
	LoginUnderTest() : sessions(
		[this](const std::string& code, const std::string& verifier) {
			exchanges.push_back(code + " " + verifier);
			if (during_exchange) during_exchange();
			return aedilis::cernere::ExchangeResult{"project-token", {"cr-organizer", "Organizer", std::nullopt, "general"}};
		},
		authority.function(), [this] { return portus::now_ms() + clock_offset; }) {}

	MeetingSession log_in() { return sessions.complete_login(sessions.begin_login({}), "code", kVerifier); }

	// Whether the login fails, for whatever reason.
	bool fails(const std::string& nonce, const std::string& code = "code", const std::string& verifier = kVerifier) {
		return throws([&] { static_cast<void>(sessions.complete_login(nonce, code, verifier)); });
	}

	static bool throws(const std::function<void()>& work) {
		try {
			work();
		} catch (const std::exception&) {
			return true;
		}
		return false;
	}

	void run(const std::string& id, Risk risk = Risk::Important, bool is_allowed = true) {
		sessions.run(id, kUpdate, risk,
			[this, is_allowed] {
				steps.emplace_back("acl");
				return is_allowed;
			},
			[this](const MeetingSessions::Check& is_current) {
				CHECK(is_current());
				steps.emplace_back("execute");
				if (during_execution) during_execution();
			});
	}

	FakeAuthority authority;
	std::vector<std::string> exchanges;
	std::function<void()> during_exchange;
	std::function<void()> during_execution;
	std::int64_t clock_offset = 0;
	Steps steps;
	MeetingSessions sessions;
};

}

AEDILIS_TEST(a_login_binds_an_opaque_session) {
	LoginUnderTest login;
	const MeetingSession session = login.log_in();
	CHECK(aedilis::cernere::is_capability(session.id));
	CHECK(session.grant.session_binding == aedilis::cernere::sha256_base64url(session.id));
	CHECK(session.grant.user.id == "cr-organizer");
	CHECK(portus::iso_time(session.expires_at) == session.grant.expires_at);
	CHECK(login.exchanges == (Steps{"code " + kVerifier}));
	CHECK(login.sessions.check(session.id).id == session.id);
	CHECK(refusal_of([&] { return login.sessions.check("unknown"); }) == kExpired);
}

AEDILIS_TEST(a_nonce_works_once) {
	LoginUnderTest login;
	const std::string nonce = login.sessions.begin_login({});
	CHECK(!login.fails(nonce));
	CHECK(refusal_of([&] { return login.sessions.complete_login(nonce, "code", kVerifier); }) == kLogInAgain);
	CHECK(login.exchanges.size() == 1);
}

AEDILIS_TEST(a_login_is_not_repeated_when_its_outcome_is_unknown) {
	LoginUnderTest login;
	const std::string nonce = login.sessions.begin_login({});
	login.during_exchange = [&] {
		CHECK(login.fails(nonce));	// a second request with the same nonce
		throw std::runtime_error("outcome unknown");
	};
	CHECK_THROWS_MESSAGE(login.sessions.complete_login(nonce, "code", kVerifier), std::runtime_error,
		"outcome unknown");
	CHECK(login.fails(nonce));
	CHECK(login.exchanges.size() == 1);
}

AEDILIS_TEST(a_logout_with_the_nonce_ends_the_session_it_made) {
	LoginUnderTest login;
	const std::string nonce = login.sessions.begin_login({});
	const MeetingSession session = login.sessions.complete_login(nonce, "code", kVerifier);
	login.sessions.log_out({}, nonce);
	CHECK(login.authority.actions() == (Steps{"bind", "revoke"}));
	CHECK(refusal_of([&] { return login.sessions.check(session.id); }) == kExpired);
	CHECK(login.fails(nonce));
}

AEDILIS_TEST(a_logout_during_the_exchange_wins) {
	LoginUnderTest login;
	const std::string nonce = login.sessions.begin_login({});
	login.during_exchange = [&] { login.sessions.log_out({}, nonce); };
	CHECK(refusal_of([&] { return login.sessions.complete_login(nonce, "code", kVerifier); })
		== "401 ログインが中断されました");
	CHECK(login.authority.calls().empty());
}

AEDILIS_TEST(a_logout_during_the_bind_revokes_the_grant) {
	LoginUnderTest login;
	const std::string nonce = login.sessions.begin_login({});
	login.authority.override_answer("bind", [&](Json&) { login.sessions.log_out({}, nonce); });
	CHECK(login.fails(nonce));
	CHECK(login.authority.actions() == (Steps{"bind", "revoke"}));
}

AEDILIS_TEST(a_login_needs_a_verifier_a_code_and_time) {
	LoginUnderTest login;
	CHECK(login.fails(login.sessions.begin_login({}), "code", "short"));
	CHECK(login.fails(login.sessions.begin_login({}), ""));
	CHECK(login.fails(login.sessions.begin_login({}), std::string(2049, 'c')));
	const std::string nonce = login.sessions.begin_login({});
	login.clock_offset = kLoginAttemptMs + 1;
	CHECK(login.fails(nonce));
	CHECK(login.exchanges.empty());
}

AEDILIS_TEST(a_grant_must_be_ours_and_short) {
	for (const auto& [key, value] : {std::pair("projectKey", Json("other")),
			 std::pair("expiresAt", Json(portus::iso_time(portus::now_ms() + kMaxSessionMs + 60'000)))}) {
		LoginUnderTest login;
		login.authority.override_answer("bind", [&](Json& answer) { answer.set(key, value); });
		CHECK(login.fails(login.sessions.begin_login({})));
		CHECK(login.authority.actions().back() == "revoke");
	}
}

AEDILIS_TEST(a_new_login_replaces_the_previous_one) {
	LoginUnderTest login;
	const std::string first = login.sessions.begin_login({});
	const std::string second = login.sessions.begin_login(first);
	CHECK(login.fails(first));
	CHECK(!login.fails(second));
}

AEDILIS_TEST(logins_under_way_are_limited) {
	LoginUnderTest login;
	for (std::size_t i = 0; i < kMaxLoginAttempts; ++i) static_cast<void>(login.sessions.begin_login({}));
	CHECK(refusal_of([&] { return login.sessions.begin_login({}); }) == "429 時間をおいてログインしてください");
	login.clock_offset = kLoginAttemptMs;
	CHECK(!login.fails(login.sessions.begin_login({})));
}

AEDILIS_TEST(a_failed_check_ends_the_session_for_everybody) {
	LoginUnderTest login;
	const std::string id = login.log_in().id;
	bool is_outer = true;
	login.authority.override_answer("check", [&](Json&) {
		if (!is_outer) throw std::runtime_error("unavailable");
		is_outer = false;
		// Another request asks at the same time and fails. The good answer must not bring the session back.
		CHECK_THROWS_MESSAGE(login.sessions.check(id), std::runtime_error, "unavailable");
	});
	CHECK(refusal_of([&] { return login.sessions.check(id); }) == kExpired);
	CHECK(refusal_of([&] { return login.sessions.check(id); }) == kExpired);
}

AEDILIS_TEST(a_session_ends_at_its_time) {
	LoginUnderTest login;
	const MeetingSession session = login.log_in();
	login.clock_offset = session.expires_at - portus::now_ms() + 1;
	CHECK(refusal_of([&] { return login.sessions.check(session.id); }) == kExpired);
	CHECK(refusal_of([&] { login.run(session.id); }) == kExpired);
	CHECK(login.authority.actions() == (Steps{"bind"}));
}

AEDILIS_TEST(a_check_never_extends_the_session) {
	LoginUnderTest login;
	const MeetingSession session = login.log_in();
	login.authority.override_answer("check", [&](Json& answer) {
		answer.set("expiresAt", portus::iso_time(session.expires_at + 1000));
	});
	CHECK(refusal_of([&] { return login.sessions.check(session.id); }) == kExpired);
}

AEDILIS_TEST(an_operation_runs_after_its_permit_and_the_permissions) {
	LoginUnderTest login;
	const std::string id = login.log_in().id;
	login.run(id);
	CHECK(login.authority.actions() == (Steps{"bind", "authorize", "consume"}));
	CHECK(login.steps == (Steps{"acl", "execute"}));
	const Json& consumed = login.authority.calls().back().body;
	CHECK(consumed.at("action").as_string() == "meetings.update");
	CHECK(consumed.at("resource").as_string() == "/api/meetings/one");
	CHECK(consumed.at("requestId").as_string() == "request-one");
	CHECK(consumed.at("sessionBinding").as_string() == aedilis::cernere::sha256_base64url(id));
	CHECK(consumed.at("contentDigest").as_string() == aedilis::cernere::sha256_base64url(kUpdate.body));
}

AEDILIS_TEST(a_refused_operation_does_not_run) {
	LoginUnderTest login;
	const std::string id = login.log_in().id;
	CHECK(LoginUnderTest::throws([&] { login.run(id, Risk::Important, false); }));
	CHECK(login.steps == (Steps{"acl"}));
	CHECK_THROWS_MESSAGE(login.run(id, Risk::SensitiveRead), aedilis::cernere::CompositeError,
		"Invalid service operation permit or risk mismatch");
	CHECK(login.steps == (Steps{"acl"}));
}

AEDILIS_TEST(a_logout_before_the_operation_wins) {
	LoginUnderTest login;
	const std::string id = login.log_in().id;
	login.authority.override_answer("consume", [&](Json&) { login.sessions.log_out(id, {}); });
	CHECK(LoginUnderTest::throws([&] { login.run(id); }));
	CHECK(login.steps.empty());
}

AEDILIS_TEST(an_operation_with_an_unknown_outcome_runs_once) {
	LoginUnderTest login;
	const std::string id = login.log_in().id;
	login.during_execution = [] { throw std::runtime_error("DB outcome unknown"); };
	CHECK_THROWS_MESSAGE(login.run(id), std::runtime_error, "DB outcome unknown");
	CHECK(login.steps == (Steps{"acl", "execute"}));
}

AEDILIS_TEST(closing_ends_every_login) {
	LoginUnderTest login;
	const std::string id = login.log_in().id;
	const std::string nonce = login.sessions.begin_login({});
	login.sessions.close();
	CHECK(refusal_of([&] { return login.sessions.check(id); }) == kExpired);
	CHECK(login.fails(nonce));
}
