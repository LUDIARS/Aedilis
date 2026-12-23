#pragma once
// meeting_meet and meet_external_space: the Google space of a meeting, or of an event that GLab holds (space-store.ts;
// meet.md §3.2 S10–S17, §7.10). Every function throws persistence::DatabaseError.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "meet/meet_api.hpp"
#include "persistence/sql_session.hpp"
#include "portus/json.hpp"

namespace aedilis::meet {

enum class SpaceKind {
	Meeting,
	GlabEvent,
};

// What a space is for.
struct SpaceOwner {
	SpaceKind kind = SpaceKind::Meeting;
	std::string id;

	[[nodiscard]] auto operator<=>(const SpaceOwner&) const = default;
};

// The steps of making a space, as stored and sent.
inline constexpr std::string_view kSpaceCreating = "creating";			// Google is about to be asked
inline constexpr std::string_view kSpaceUncertain = "uncertain";		// Google may or may not have made one
inline constexpr std::string_view kSpaceConfiguring = "configuring";	// made, but not set up yet
inline constexpr std::string_view kSpaceReady = "ready";

struct StoredSpace {
	std::string organizer_id;	// whose account hosts it
	std::string creator_id;		// who asked for it
	std::optional<std::string> name;
	std::optional<std::string> uri;
	std::string status;

	[[nodiscard]] bool is_ready() const noexcept { return status == kSpaceReady; }
};

[[nodiscard]] std::optional<StoredSpace> find_space(persistence::SqlSession& session, const SpaceOwner& owner);

// Note that Google is about to be asked. Fails when there is a space already.
void insert_space(persistence::SqlSession& session, const SpaceOwner& owner, const std::string& organizer_id,
	const std::string& creator_id, std::int64_t now_ms);
// Keep the space that Google made; it is still to be set up.
void store_made_space(persistence::SqlSession& session, const SpaceOwner& owner, const GoogleSpace& made,
	std::int64_t now_ms);
void store_space_status(persistence::SqlSession& session, const SpaceOwner& owner, std::string_view status,
	std::int64_t now_ms);

// Whether a space hangs on the Google account of this user, as its host or as the person who asked for it. Only the
// spaces of meetings count.
[[nodiscard]] bool is_google_account_in_use(persistence::SqlSession& session, const std::string& user_id);

// The answer about a space: its address only once it is ready, and the status "none" without one.
[[nodiscard]] portus::Json space_json(const std::optional<StoredSpace>& space);

}
