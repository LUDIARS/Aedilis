#include "checkin/attendance_notifier.hpp"

#include <cstddef>
#include <exception>
#include <string_view>
#include <utility>

#include "portus/json.hpp"

namespace aedilis::checkin {

namespace {

constexpr std::size_t kMaxWaitingEvents = 256;
constexpr int kTimeoutMs = 10000;
constexpr std::size_t kMaxResponseBytes = 1024 * 1024;
constexpr std::string_view kFailed = "[checkin] memoria webhook failed: ";

std::string event_body(const AttendanceEvent& event) {
	return portus::Json::object({
		{"type", "attendance.checked_in"},
		{"userId", event.user_id},
		{"facilityId", event.facility_id},
		{"checkedInAt", event.checked_in_at},
		{"reservationId", event.reservation_id ? portus::Json(*event.reservation_id) : portus::Json()},
		{"source", "aedilis"},
	}).dump();
}

}

AttendanceNotifier::AttendanceNotifier(std::string url, portus::Logger log, http::HttpCall call)
	: url_(std::move(url)), log_(std::move(log)), call_(std::move(call)), worker_(1, kMaxWaitingEvents) {}

AttendanceNotifier::~AttendanceNotifier() {
	cancelled_->store(true);
}

void AttendanceNotifier::notify(const AttendanceEvent& event) {
	if (url_.empty()) return;
	const bool is_queued = worker_.submit([this, body = event_body(event)] { send(body); });
	if (!is_queued) log_.warn(std::string(kFailed) + "too many events are waiting");
}

void AttendanceNotifier::send(const std::string& body) const {
	if (cancelled_->load()) return;
	portus::FetchRequest request;
	request.method = "POST";
	request.headers = {{"content-type", "application/json"}};
	request.body = body;
	request.timeout_ms = kTimeoutMs;
	request.max_response_bytes = kMaxResponseBytes;
	request.return_redirects = true;	// not followed; reported by its status
	request.cancel = cancelled_;
	try {
		const portus::FetchResponse response = call_(url_, request);
		if (!response.ok()) log_.warn("[checkin] memoria webhook non-2xx: " + std::to_string(response.status));
	} catch (const portus::FetchCancelled&) {
		// The service is stopping.
	} catch (const std::exception& error) {
		// Portus names at most the host in these messages, never the path or the query.
		log_.warn(std::string(kFailed) + error.what());
	}
}

}
