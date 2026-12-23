// Calls to Google (meet.md §4.1, §9.1-8).
#include "meet/google_http.hpp"

#include <atomic>
#include <memory>
#include <string>

#include "portus/util.hpp"
#include "support/fake_google.hpp"
#include "support/refusal.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::meet;
using aedilis::testing::fetch_answer;
using aedilis::testing::refusal_of;

constexpr const char* kUrl = "https://google.example/";

std::string refusal_to(int status, const std::string& body) {
	return refusal_of([&] {
		return google_json([&](const std::string&, const portus::FetchRequest&) { return fetch_answer(status, body); },
			kUrl, {}, MeetOperation{});
	});
}

// The request that goes out for this operation.
portus::FetchRequest sent_for(const MeetOperation& operation) {
	portus::FetchRequest sent;
	static_cast<void>(google_json([&sent](const std::string&, const portus::FetchRequest& request) {
		sent = request;
		return fetch_answer(200, "{}");
	}, kUrl, {}, operation));
	return sent;
}

}

AEDILIS_TEST(google_is_asked_within_limits) {
	const portus::FetchRequest direct = sent_for(MeetOperation{});
	CHECK(direct.timeout_ms == 15000);
	CHECK(!direct.return_redirects);
	CHECK(direct.max_response_bytes == 1024 * 1024);
	CHECK(!direct.cancel);
}

AEDILIS_TEST(a_delegated_call_ends_with_its_delegation) {
	MeetOperation operation;
	operation.cancel = std::make_shared<std::atomic<bool>>(false);
	operation.expires_at = portus::now_ms() + 5000;
	const portus::FetchRequest near_the_end = sent_for(operation);
	CHECK(near_the_end.timeout_ms > 0);
	CHECK(near_the_end.timeout_ms <= 5000);
	CHECK(near_the_end.cancel == operation.cancel);
	operation.expires_at = portus::now_ms() + 60'000;
	CHECK(sent_for(operation).timeout_ms == 15000);
	operation.expires_at = portus::now_ms() - 1;
	CHECK(sent_for(operation).timeout_ms == 1);
}

AEDILIS_TEST(google_failures_tell_only_the_status) {
	CHECK(refusal_to(200, "{}").empty());
	CHECK(refusal_to(403, R"({"error":"secret detail"})") == "503 Googleの認可・設定を確認してください（HTTP 403）");
	CHECK(refusal_to(200, "<html>") == "503 Googleの応答を確認できませんでした");
	CHECK(refusal_to(204, "") == "503 Googleの応答を確認できませんでした");
	const std::string lost = refusal_of([] {
		return google_json([](const std::string&, const portus::FetchRequest&) -> portus::FetchResponse {
			throw portus::FetchError("redirect to https://elsewhere.example");
		}, kUrl, {}, MeetOperation{});
	});
	CHECK(lost == "503 Googleへの接続結果を確認できませんでした");
}
