#pragma once
// meeting_glab_handoff: meetings whose final date became an event of GLab (glab-handoff-state.ts). The snapshot is
// never changed and stays after a cancellation, so that a lost reply never creates a second event.
// Every function throws persistence::DatabaseError.
#include <optional>
#include <string>
#include <string_view>

#include "persistence/sql_session.hpp"

namespace aedilis::meetings {

// The snapshot's JSON, or nullopt while the meeting belongs to Aedilis.
[[nodiscard]] std::optional<std::string> find_glab_snapshot(persistence::SqlSession& session,
	std::string_view meeting_id);

void insert_glab_snapshot(persistence::SqlSession& session, std::string_view meeting_id,
	std::string_view snapshot_json);

// Throws MeetingRefusal (409) for a meeting that GLab holds: only GLab may change it.
void require_local_meeting(persistence::SqlSession& session, std::string_view meeting_id);

}
