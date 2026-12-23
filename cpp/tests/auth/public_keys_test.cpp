// Fetching Cernere's public keys and keeping them when Cernere is down (auth.md §4.2, §9.10-4).
#include "auth/public_keys.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "portus/crypto.hpp"
#include "portus/event_loop.hpp"
#include "portus/thread_pool.hpp"
#include "support/memory_log_sink.hpp"
#include "support/test.hpp"
#include "support/wait.hpp"

namespace {

using aedilis::testing::wait_until;
using portus::Json;

constexpr std::chrono::milliseconds kShort{20};
constexpr std::chrono::milliseconds kNever = std::chrono::hours(1);

Json key_set(const std::string& kid, std::size_t key_bytes = 32) {
	return Json::object({{"keys", Json::array({Json::object(
		{{"kid", kid}, {"public_key", portus::base64_encode(std::string(key_bytes, 'k'))}})})}});
}

// A refresh of one key ring from answers the test chooses. The answers are used in order; the last one repeats.
class RefreshUnderTest {
public:
	RefreshUnderTest(std::vector<Json> answers, aedilis::auth::PublicKeyPeriods periods)
		: answers_(std::move(answers)),
		  refresh_(loop_.loop(), workers_, ring_, [this] { return next_answer(); },
			  portus::Logger("auth", portus::LogLevel::Debug, {sink_}), periods) {}

	[[nodiscard]] aedilis::auth::PublicKeyRefresh& refresh() { return refresh_; }
	[[nodiscard]] std::size_t key_count() const { return ring_->size(); }
	[[nodiscard]] int fetches() const { return fetches_.load(); }
	[[nodiscard]] bool has_logged(std::string_view text) const {
		return std::ranges::any_of(sink_->records(), [text](const portus::LogRecord& record) {
			return record.msg.contains(text);
		});
	}

private:
	// null stands for an unreachable Cernere.
	Json next_answer() {
		const auto index = static_cast<std::size_t>(fetches_.fetch_add(1));
		Json answer = answers_[std::min(index, answers_.size() - 1)];
		if (answer.is_null()) throw std::runtime_error("fetch failed: 503");
		return answer;
	}

	const std::vector<Json> answers_;
	std::atomic<int> fetches_ = 0;
	const std::shared_ptr<portus::PasetoKeyRing> ring_ = std::make_shared<portus::PasetoKeyRing>();
	const std::shared_ptr<aedilis::testing::MemoryLogSink> sink_ = std::make_shared<aedilis::testing::MemoryLogSink>();
	portus::LoopThread loop_;
	portus::ThreadPool workers_{1};
	aedilis::auth::PublicKeyRefresh refresh_;
};

}

AEDILIS_TEST(public_keys_are_read_from_the_well_known_path) {
	std::string called;
	const Json keys = aedilis::auth::fetch_public_keys(
		[&called](const std::string& url, const portus::FetchRequest& request) {
			called = request.method + " " + url;
			portus::FetchResponse response;
			response.status = 200;
			response.body = R"({"keys":[]})";
			return response;
		},
		"http://127.0.0.1:8080", nullptr);
	CHECK(called == "GET http://127.0.0.1:8080/.well-known/cernere-public-key");
	CHECK(keys.at("keys").is_array());
}

AEDILIS_TEST(public_key_answer_other_than_2xx_is_a_failure) {
	CHECK_THROWS_MESSAGE(aedilis::auth::fetch_public_keys(
		[](const std::string&, const portus::FetchRequest&) {
			portus::FetchResponse response;
			response.status = 503;
			return response;
		},
		"http://127.0.0.1:8080", nullptr), std::runtime_error, "fetch failed: 503");
}

AEDILIS_TEST(key_refresh_loads_keys_at_the_start) {
	RefreshUnderTest under_test({key_set("one")}, {.refresh = kNever, .retry_without_keys = kNever});
	under_test.refresh().start();
	CHECK(wait_until([&] { return under_test.has_logged("[auth] public keys refreshed: +1 total=1"); }));
	CHECK(under_test.key_count() == 1);
}

AEDILIS_TEST(key_refresh_retries_soon_while_there_is_no_key) {
	RefreshUnderTest under_test({Json(), Json(), key_set("one")}, {.refresh = kNever, .retry_without_keys = kShort});
	under_test.refresh().start();
	CHECK(wait_until([&] { return under_test.key_count() == 1; }));
	CHECK(under_test.has_logged("[auth] refresh failed: fetch failed: 503 (cache=0)"));
	// One key is enough to go back to the regular period.
	CHECK(!wait_until([&] { return under_test.fetches() > 3; }, 5 * kShort));
}

AEDILIS_TEST(failed_key_refresh_keeps_the_keys) {
	RefreshUnderTest under_test({key_set("one"), Json()}, {.refresh = kShort, .retry_without_keys = kNever});
	under_test.refresh().start();
	CHECK(wait_until([&] { return under_test.has_logged("[auth] refresh failed: fetch failed: 503 (cache=1)"); }));
	CHECK(under_test.key_count() == 1);
}

AEDILIS_TEST(keys_of_another_length_are_skipped) {
	RefreshUnderTest under_test({key_set("short", 31)}, {.refresh = kNever, .retry_without_keys = kNever});
	under_test.refresh().start();
	CHECK(wait_until([&] { return under_test.has_logged("[auth] skipped kid=short (length=31)"); }));
	CHECK(under_test.key_count() == 0);
}

AEDILIS_TEST(stopped_key_refresh_fetches_no_more) {
	RefreshUnderTest under_test({key_set("one")}, {.refresh = kShort, .retry_without_keys = kShort});
	under_test.refresh().start();
	CHECK(wait_until([&] { return under_test.fetches() > 1; }));
	under_test.refresh().stop();
	const int fetches = under_test.fetches();
	// One fetch may have been handed to the worker before the stop.
	CHECK(!wait_until([&] { return under_test.fetches() > fetches + 1; }, 5 * kShort));
}
