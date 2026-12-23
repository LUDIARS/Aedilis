#pragma once
// What GLab does with a meeting whose date becomes its event (registerGlabHandoff). All are MeetingHandler.
#include "meetings/meeting_request.hpp"
#include "portus/http.hpp"

namespace aedilis::meetings {

// POST /{id}/glab-event/finalize: {slotId, revision} gives the snapshot for the event.
[[nodiscard]] portus::Reply post_glab_finalization(const MeetingServices& services, MeetingRequest& request);
// POST /{id}/glab-event/cancel
[[nodiscard]] portus::Reply post_glab_cancellation(const MeetingServices& services, MeetingRequest& request);

}
