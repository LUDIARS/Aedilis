#pragma once
// Who may hold a meeting and who may answer (participation-policy.ts; meetings-core.md §7.2).
#include <optional>

#include "booking_access/audience.hpp"
#include "meetings/meeting_actor.hpp"

namespace aedilis::meetings {

// Throws MeetingRefusal (401) unless the caller is a Cernere user.
void require_registered_organizer(const MeetingActor& actor);

// Throws MeetingRefusal (401) unless the caller is a Cernere user or the meeting accepts guests.
void require_responder(bool accepts_guests, const MeetingActor& actor);

// Whether the meeting accepts answers without a login. Only a public one can: asking for it with another audience
// throws MeetingRefusal (400), and changing the audience ends it. Without a request the current setting stays.
[[nodiscard]] bool resolve_guest_setting(std::optional<bool> requested, booking_access::Visibility visibility,
	bool current = false);

}
