#pragma once
// Calls to Google's APIs (googleJson; meet.md §4.1).
#include <string>

#include "http/http_call.hpp"
#include "meet/meet_operation.hpp"
#include "portus/json.hpp"
#include "portus/net.hpp"

namespace aedilis::meet {

// Send request and return the JSON of the answer. Its time limit, size limit and cancellation are set here. Blocks for
// at most 15 seconds. Throws MeetingRefusal (503) when there is no answer, when it is a refusal and when it is not
// JSON; nothing of the answer is in the message but its status.
[[nodiscard]] portus::Json google_json(const http::HttpCall& call, const std::string& url,
	portus::FetchRequest request, const MeetOperation& operation);

}
