#pragma once
// The Google space of a meeting and of an event that GLab holds (meet.md §2.5–§2.8).
#include "meet/meet_request.hpp"
#include "meetings/meeting_store.hpp"

namespace aedilis::meet {

// Throws meetings::MeetingRefusal (409) unless people may take part in the meeting online and it is not cancelled.
void require_online_meeting(const meetings::Meeting& meeting);

// Each of these is a MeetHandler.
[[nodiscard]] portus::Reply get_event_space(const MeetServices& services, MeetRequest& request);
[[nodiscard]] portus::Reply post_event_space(const MeetServices& services, MeetRequest& request);
[[nodiscard]] portus::Reply get_meeting_space(const MeetServices& services, MeetRequest& request);
[[nodiscard]] portus::Reply post_meeting_space(const MeetServices& services, MeetRequest& request);

}
