#pragma once
// meeting_device: the browsers that may act as an identity (meetings-session.md §3.2 I4, D1–D5, H1).
// Every function throws persistence::DatabaseError.
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "meetings/meeting_actor.hpp"
#include "persistence/sql_session.hpp"

namespace aedilis::meetings {

// The identity a device cookie stands for, or nullopt when the value is not valid now. A participant who came through
// Discord counts only for the meeting they were invited to, and any other identity only when no meeting is given.
[[nodiscard]] std::optional<MeetingIdentity> find_device_identity(persistence::SqlSession& session,
	const std::optional<std::string>& cookie_value, const std::optional<std::string>& discord_meeting_id,
	std::int64_t now_ms);

// Let one more browser act as the identity. Returns the cookie value, which is not stored anywhere here.
// Expired devices of everybody are removed on the way.
[[nodiscard]] std::string add_device(persistence::SqlSession& session, std::string_view owner_id,
	std::chrono::seconds lifetime, std::int64_t now_ms);

// Forget the device of a cookie value.
void remove_device(persistence::SqlSession& session, std::string_view cookie_value);

void remove_devices_of(persistence::SqlSession& session, std::string_view owner_id);

}
