#pragma once
// What a notice says and when a failed one is tried again (outbox.ts; meetings-session.md §7.11). Pure decisions.
#include <cstdint>
#include <exception>
#include <string>
#include <string_view>

#include "meetings/notice_store.hpp"

namespace aedilis::meetings {

// The message: what happened and the link to the meeting. It leaves out the title and everything people wrote, which
// stay on the meeting's page. event is meeting_outbox.event.
[[nodiscard]] std::string notice_text(std::string_view event, std::string_view meeting_id,
	std::string_view public_origin);

// What to store after a delivery failed with error. attempts counts the failed ones before it. Discord's refusal of
// the message itself is final; otherwise the wait doubles up to an hour until max_attempts have failed.
[[nodiscard]] FailedDelivery next_attempt(const std::exception& error, std::int64_t attempts, int max_attempts,
	std::int64_t now_ms);

}
