#pragma once
// The Google Meet REST API v2 as far as Aedilis uses it (MeetApi; meet.md §4.2 M1–M5, §7.9).
#include <optional>
#include <string>

#include "http/http_call.hpp"
#include "meet/meet_operation.hpp"
#include "portus/json.hpp"

namespace aedilis::meet {

struct GoogleSpace {
	std::string name;	// "spaces/…"
	std::string uri;	// "https://meet.google.com/…"
};

// Every call is made with the access token of the account that hosts the spaces. Throws MeetingRefusal, and what
// operation.assert_current throws. Thread-safety: thread-safe, if call is.
class MeetApi {
public:
	explicit MeetApi(http::HttpCall call);

	// Make a space that only invited people enter by themselves. Each call makes another one, so do not repeat it
	// after a failure: Google may have made the space.
	[[nodiscard]] GoogleSpace create_space(const std::string& token, const MeetOperation& operation) const;

	// Let the hosts moderate, transcribe every conference and make cohost (an email address) a co-host. Repeat it
	// after a failure: what is already set stays.
	void configure_space(const std::string& token, const std::string& space_name,
		const std::optional<std::string>& cohost, const MeetOperation& operation) const;

private:
	struct Call {
		const char* method;
		std::string path;	// after ".../v2"
		std::optional<portus::Json> body;
	};

	portus::Json send(const std::string& token, const Call& call, const MeetOperation& operation) const;
	[[nodiscard]] std::optional<portus::Json> find_member(const std::string& token, const std::string& space_name,
		const std::string& email, const MeetOperation& operation) const;

	http::HttpCall call_;
};

}
