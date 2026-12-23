#pragma once
// What the meeting code refuses a request with.
#include <string>
#include <utility>

#include "meetings/meeting_refusal.hpp"

namespace aedilis::testing {

// "<status> <sentence>", or "" when work is not refused.
template<class Work>
[[nodiscard]] std::string refusal_of(Work&& work) {
	try {
		static_cast<void>(std::forward<Work>(work)());
	} catch (const meetings::MeetingRefusal& refusal) {
		return std::to_string(refusal.status()) + " " + refusal.what();
	}
	return "";
}

}
