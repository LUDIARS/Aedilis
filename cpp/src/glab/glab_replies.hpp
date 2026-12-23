#pragma once
// The replies of the delegation itself, as opposed to those of the operation behind it (glab.md §2.2).
#include <functional>
#include <string_view>

#include "portus/http.hpp"
#include "portus/log.hpp"

namespace aedilis::glab {

// {"error":<error>}, which nobody may keep.
[[nodiscard]] portus::Reply refusal_reply(int status, std::string_view error);

// 403: no operation is delegated at this address.
[[nodiscard]] portus::Reply unclassified_reply();

// {"error":"delegated_request_ended_or_invalid"}: 408 when the request has ended, 413 when its body is too large.
[[nodiscard]] portus::Reply ended_reply(int status);

// work(), or the reply for its failure: a MeetingRefusal with its own sentence, and 503 with the text unconfirmed for
// anything unexpected, whose kind is logged. Lets DelegationEnded pass.
[[nodiscard]] portus::Reply reply_of(const std::function<portus::Reply()>& work, std::string_view unconfirmed,
	const portus::Logger& log);

}
