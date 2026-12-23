#pragma once
// What a request with a meeting session does, for the permit Cernere gives (operation-policy.ts;
// meetings-session.md §2.5). The actions and risks must match the service operations configured in Cernere.
#include <optional>
#include <string>
#include <string_view>

#include "cernere/composite_metadata.hpp"

namespace aedilis::meetings {

struct MeetingOperation {
	std::string action;
	cernere::ServiceOperationRisk risk = cernere::ServiceOperationRisk::Important;
	std::string meeting_id;		// as written in the path, not percent-decoded; "" for operations on no meeting
	std::string response_id;	// the same; "" for operations on no answer
	bool needs_owner = false;	// only the organizer may do it

	[[nodiscard]] bool operator==(const MeetingOperation&) const = default;
};

// path follows "/api/meetings" and is "/" for the collection. Throws MeetingRefusal (403) for a request that is not
// listed; HEAD never is.
[[nodiscard]] MeetingOperation meeting_operation(std::string_view method, std::string_view path);

}
