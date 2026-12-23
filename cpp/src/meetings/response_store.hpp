#pragma once
// meeting_response: the answers to a meeting (meetings-core.md §3.2 R2, R3, M2, M6–M8).
// Every function throws persistence::DatabaseError.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "meetings/response_input.hpp"
#include "persistence/sql_session.hpp"
#include "portus/json.hpp"

namespace aedilis::meetings {

struct MeetingResponse {
	std::string id;
	std::string owner_id;	// a meeting identity, never shown to anybody
	std::string name;
	std::string comment;
	std::string topic;
	std::string answers_json;
	bool is_online_by_default = false;
	std::string online_json;
	std::int64_t revision = 0;
};

// In a stable order.
[[nodiscard]] std::vector<MeetingResponse> list_responses(persistence::SqlSession& session,
	std::string_view meeting_id);

[[nodiscard]] std::optional<MeetingResponse> find_response(persistence::SqlSession& session,
	std::string_view meeting_id, std::string_view id);
// Throws MeetingRefusal (404) when the meeting has no such answer.
[[nodiscard]] MeetingResponse require_response(persistence::SqlSession& session, std::string_view meeting_id,
	std::string_view id);

void insert_response(persistence::SqlSession& session, std::string_view meeting_id, std::string_view owner_id,
	const ResponseInput& input);
void replace_response(persistence::SqlSession& session, std::string_view id, const ResponseInput& input);
// Only the choices, after the meeting's slots have changed.
void replace_choices(persistence::SqlSession& session, std::string_view id, const portus::Json& answers,
	const portus::Json& online);
void remove_response(persistence::SqlSession& session, std::string_view id);

}
