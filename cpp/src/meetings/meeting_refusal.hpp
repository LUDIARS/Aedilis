#pragma once
// A request the meeting API refuses with a sentence for the person who sent it (MeetingError).
#include <stdexcept>
#include <string>

namespace aedilis::meetings {

// what() is shown to the person as it is. It must not hold details of a failure.
class MeetingRefusal : public std::runtime_error {
public:
	MeetingRefusal(int status, const std::string& message) : std::runtime_error(message), status_(status) {}

	[[nodiscard]] int status() const noexcept { return status_; }

private:
	int status_;
};

}
