// The webhook of Memoria's relay (checkin.md §4.1).
#include "checkin/attendance_notifier.hpp"

#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "support/memory_log_sink.hpp"
#include "support/test.hpp"
#include "support/wait.hpp"

namespace {

using aedilis::checkin::AttendanceEvent;
using aedilis::checkin::AttendanceNotifier;

constexpr const char* kUrl = "https://relay.example/hook?key=private";

const AttendanceEvent kWalkIn{"user-alice", "room-101", 1000, std::nullopt};

// Records the requests and answers with a status, or fails.
class Relay {
public:
	explicit Relay(int status) : status_(status) {}

	aedilis::http::HttpCall call() {
		return [this](const std::string& url, const portus::FetchRequest& request) {
			const std::lock_guard lock(mutex_);
			requests_.emplace_back(url, request);
			if (status_ == 0) throw std::runtime_error("cannot connect to relay.example:443");
			portus::FetchResponse response;
			response.status = status_;
			return response;
		};
	}

	[[nodiscard]] std::vector<std::pair<std::string, portus::FetchRequest>> requests() const {
		const std::lock_guard lock(mutex_);
		return requests_;
	}

private:
	const int status_;	// 0: no connection
	mutable std::mutex mutex_;
	std::vector<std::pair<std::string, portus::FetchRequest>> requests_;
};

// What is logged when the relay behaves in a way.
std::vector<portus::LogRecord> logged_with(int status) {
	const auto sink = std::make_shared<aedilis::testing::MemoryLogSink>();
	Relay relay(status);
	{
		AttendanceNotifier notifier(kUrl, portus::Logger("app", portus::LogLevel::Info, {sink}), relay.call());
		notifier.notify(kWalkIn);
		CHECK(aedilis::testing::wait_until([&relay] { return relay.requests().size() == 1; }));
	}
	return sink->records();
}

}

AEDILIS_TEST(attendance_is_announced_in_order) {
	Relay relay(204);
	AttendanceNotifier notifier(kUrl, portus::Logger(), relay.call());
	notifier.notify(kWalkIn);
	notifier.notify({"user-bob", "room-101", 2000, "booking"});
	CHECK(aedilis::testing::wait_until([&relay] { return relay.requests().size() == 2; }));
	const auto requests = relay.requests();
	if (requests.size() != 2) return;
	const portus::FetchRequest& first = requests.front().second;
	CHECK(requests.front().first == kUrl);
	CHECK(first.method == "POST");
	CHECK(first.headers == (decltype(first.headers){{"content-type", "application/json"}}));
	CHECK(first.timeout_ms == 10000);
	CHECK(first.return_redirects);
	CHECK(first.body == R"({"type":"attendance.checked_in","userId":"user-alice","facilityId":"room-101",)"
		R"("checkedInAt":1000,"reservationId":null,"source":"aedilis"})");
	CHECK(requests.back().second.body == R"({"type":"attendance.checked_in","userId":"user-bob",)"
		R"("facilityId":"room-101","checkedInAt":2000,"reservationId":"booking","source":"aedilis"})");
}

AEDILIS_TEST(attendance_is_not_announced_without_a_url) {
	Relay relay(204);
	{
		AttendanceNotifier notifier("", portus::Logger(), relay.call());
		notifier.notify(kWalkIn);
	}
	CHECK(relay.requests().empty());
}

AEDILIS_TEST(failed_announcement_is_logged_without_the_url) {
	CHECK(logged_with(200).empty());
	const std::vector<portus::LogRecord> refused = logged_with(302);
	CHECK(refused.size() == 1);
	CHECK(!refused.empty() && refused.front().msg == "[checkin] memoria webhook non-2xx: 302");
	const std::vector<portus::LogRecord> failed = logged_with(0);
	CHECK(failed.size() == 1);
	CHECK(!failed.empty() && failed.front().msg
		== "[checkin] memoria webhook failed: cannot connect to relay.example:443");
	for (const portus::LogRecord& record : failed) CHECK(!portus::format_json(record).contains("private"));
}
