#pragma once
// What a participant answers (responseInput; meetings-core.md §7.1).
#include <string>
#include <vector>

#include "meetings/meeting_plan.hpp"
#include "portus/json.hpp"

namespace aedilis::meetings {

struct ResponseInput {
	std::string name;
	std::string comment;
	std::string topic;
	portus::Json answers = portus::Json::object();	// slot ID → "yes", "maybe" or "no", for every slot
	bool is_online_by_default = false;
	portus::Json online = portus::Json::object();	// slot ID → boolean, for the slots the participant chose to set
};

// Throws MeetingRefusal (400) for the first problem in Node's order.
[[nodiscard]] ResponseInput read_response_input(const portus::Json& body, const std::vector<MeetingSlot>& slots);

}
