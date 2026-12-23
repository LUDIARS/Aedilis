// The Composite calls to Cernere: one credential for all, no repeated request (auth.md §4.4, §9.5).
#include "cernere/composite_client.hpp"

#include <algorithm>
#include <functional>
#include <future>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "cernere/composite_error.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::cernere;
using portus::Json;

const std::string kVerifier(43, 'v');
constexpr const char* kOrigin = "http://127.0.0.1:8080";

portus::FetchResponse response(int status, const Json& body = Json::object()) {
	portus::FetchResponse result;
	result.status = status;
	result.body = body.dump();
	return result;
}

Json credential_answer() {
	return Json::object({{"tokenType", "project"}, {"accessToken", "credential"}, {"expiresIn", 300},
		{"project", Json::object({{"key", "aedilis"}})}});
}

Json exchange_answer() {
	return Json::object({{"projectToken", "project-token"},
		{"user", Json::object({{"id", "one"}, {"role", "general"}, {"displayName", "One"}, {"email", "a@example"}})}});
}

// Cernere over HTTP: signs the project in and answers every other path with the function given.
class FakeCernere {
public:
	struct Request {
		std::string path;
		std::string body;
		std::string authorization;
	};

	explicit FakeCernere(std::function<portus::FetchResponse()> answer, Json credential = credential_answer())
		: answer_(std::move(answer)), credential_(std::move(credential)) {}

	[[nodiscard]] CompositeClient client() {
		return CompositeClient({.origin = kOrigin, .client_id = "aedilis", .client_secret = "s3cret"},
			[this](const std::string& url, const portus::FetchRequest& request) { return handle(url, request); });
	}

	[[nodiscard]] std::vector<Request> requests() const {
		const std::scoped_lock lock(mutex_);
		return requests_;
	}

	[[nodiscard]] std::vector<std::string> paths() const {
		std::vector<std::string> result;
		for (const Request& request : requests()) result.push_back(request.path);
		return result;
	}

private:
	portus::FetchResponse handle(const std::string& url, const portus::FetchRequest& request) {
		Request received{url.substr(std::string_view(kOrigin).size()), request.body, {}};
		for (const auto& [name, value] : request.headers) {
			if (name == "authorization") received.authorization = value;
		}
		const bool is_login = received.path == "/api/auth/login";
		{
			const std::scoped_lock lock(mutex_);
			requests_.push_back(std::move(received));
		}
		return is_login ? response(200, credential_) : answer_();
	}

	const std::function<portus::FetchResponse()> answer_;
	const Json credential_;
	mutable std::mutex mutex_;
	std::vector<Request> requests_;
};

}

AEDILIS_TEST(code_exchange_signs_the_project_in_first) {
	FakeCernere cernere([] { return response(200, exchange_answer()); });
	CompositeClient client = cernere.client();
	const ExchangeResult result = client.exchange("code", kVerifier);
	CHECK(result.project_token == "project-token");
	CHECK(result.user == (CernereUser{"one", "One", "a@example", "general"}));
	const auto requests = cernere.requests();
	CHECK(requests.size() == 2);
	CHECK(requests[0].path == "/api/auth/login");
	CHECK(requests[0].body == R"({"grant_type":"project_credentials","client_id":"aedilis","client_secret":"s3cret"})");
	CHECK(requests[0].authorization.empty());
	CHECK(requests[1].path == "/api/auth/exchange");
	CHECK(requests[1].body == R"({"code":"code","code_verifier":")" + kVerifier + R"("})");
	CHECK(requests[1].authorization == "Bearer credential");
}

AEDILIS_TEST(refused_code_exchange_is_not_repeated) {
	for (const int status : {401, 403, 409, 410, 503}) {
		FakeCernere cernere([status] { return response(status); });
		CompositeClient client = cernere.client();
		CHECK_THROWS_MESSAGE(client.exchange("code", kVerifier), CompositeAuthorityError,
			"Cernere service authority denied or unavailable (" + std::to_string(status) + ")");
		CHECK(cernere.paths() == std::vector<std::string>({"/api/auth/login", "/api/auth/exchange"}));
	}
}

AEDILIS_TEST(code_exchange_needs_a_pkce_verifier) {
	FakeCernere cernere([] { return response(200, exchange_answer()); });
	CompositeClient client = cernere.client();
	for (const std::string& verifier : {std::string(), std::string(42, 'v'), std::string(129, 'v'),
			 std::string(42, 'v') + "!"}) {
		CHECK_THROWS_MESSAGE(client.exchange("code", verifier), CompositeError, "PKCE verifier is required");
	}
	CHECK(cernere.requests().empty());
}

AEDILIS_TEST(code_exchange_that_returns_a_user_token_is_refused) {
	for (const char* const name : {"accessToken", "refreshToken"}) {
		Json answer = exchange_answer();
		answer.set(name, Json());
		FakeCernere cernere([&answer] { return response(200, answer); });
		CompositeClient client = cernere.client();
		CHECK_THROWS_MESSAGE(client.exchange("code", kVerifier), CompositeError, "Invalid Cernere exchange response");
	}
}

AEDILIS_TEST(project_credential_is_fetched_once_and_again_after_401) {
	int status = 200;
	FakeCernere cernere([&status] { return response(status); });
	CompositeClient client = cernere.client();
	static_cast<void>(client.call_service("check", Json::object()));
	static_cast<void>(client.call_service("check", Json::object()));
	const std::string login = "/api/auth/login";
	const std::string check = "/api/auth/service/check";
	CHECK(cernere.paths() == std::vector<std::string>({login, check, check}));
	status = 401;
	CHECK_THROWS_MESSAGE(client.call_service("check", Json::object()), CompositeAuthorityError,
		"Cernere service authority denied or unavailable (401)");
	status = 200;
	static_cast<void>(client.call_service("check", Json::object()));
	CHECK(cernere.paths() == std::vector<std::string>({login, check, check, check, login, check}));
}

AEDILIS_TEST(concurrent_calls_share_one_project_login) {
	constexpr int kCalls = 8;
	FakeCernere cernere([] { return response(200); });
	CompositeClient client = cernere.client();
	std::vector<std::future<Json>> calls;
	for (int i = 0; i < kCalls; ++i) {
		calls.push_back(
			std::async(std::launch::async, [&client] { return client.call_service("check", Json::object()); }));
	}
	for (std::future<Json>& call : calls) CHECK(call.get().is_object());
	const auto paths = cernere.paths();
	CHECK(std::ranges::count(paths, "/api/auth/login") == 1);
	CHECK(paths.size() == kCalls + 1);
}

AEDILIS_TEST(project_credential_for_another_project_is_refused) {
	for (const auto& [name, value] : std::vector<std::pair<std::string, Json>>({
			 {"tokenType", "user"},
			 {"accessToken", 1},
			 {"expiresIn", 60},
			 {"project", Json::object({{"key", "glab"}})},
		 })) {
		Json credential = credential_answer();
		credential.set(name, value);
		FakeCernere cernere([] { return response(200); }, credential);
		CompositeClient client = cernere.client();
		CHECK_THROWS_MESSAGE(client.call_service("check", Json::object()), CompositeError,
			"Invalid project credential response");
	}
}

AEDILIS_TEST(disposed_composite_client_makes_no_request) {
	FakeCernere cernere([] { return response(200); });
	CompositeClient client = cernere.client();
	static_cast<void>(client.call_service("check", Json::object()));
	client.dispose();
	CHECK_THROWS_MESSAGE(client.call_service("check", Json::object()), CompositeError, "Composite is disposed");
	CHECK(cernere.requests().size() == 2);
}
