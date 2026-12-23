#pragma once
// Tells Memoria's relay about a recorded attendance (notify.ts, CONTRACTS §5, checkin.md §4.1).
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "http/http_call.hpp"
#include "portus/log.hpp"
#include "portus/thread_pool.hpp"

namespace aedilis::checkin {

struct AttendanceEvent {
	std::string user_id;	// the only personal data that is sent
	std::string facility_id;
	std::int64_t checked_in_at = 0;
	std::optional<std::string> reservation_id;

	[[nodiscard]] bool operator==(const AttendanceEvent&) const = default;
};

// What a check-in calls once its record is stored. It must return at once: the answer to the person does not wait.
using NotifyAttendance = std::function<void(const AttendanceEvent&)>;

// Sends the events one after another from a thread of its own. An event is sent once; a failure only writes a
// warning, which never contains the URL because it may hold a secret. Thread-safety: thread-safe.
class AttendanceNotifier {
public:
	// url is MEMORIA_WEBHOOK_URL, trimmed. With "" nothing is sent.
	AttendanceNotifier(std::string url, portus::Logger log, http::HttpCall call = &portus::fetch);
	~AttendanceNotifier();	// breaks off the event being sent and drops the waiting ones, as a stop of Node does
	AttendanceNotifier(const AttendanceNotifier&) = delete;
	AttendanceNotifier& operator=(const AttendanceNotifier&) = delete;

	// Queue the event, or drop it with a warning when too many are waiting.
	void notify(const AttendanceEvent& event);

private:
	void send(const std::string& body) const;

	const std::string url_;
	const portus::Logger log_;
	const http::HttpCall call_;
	const std::shared_ptr<std::atomic<bool>> cancelled_ = std::make_shared<std::atomic<bool>>(false);
	// Last, so that its thread ends before the members above go away.
	portus::ThreadPool worker_;
};

}
