#pragma once
// Making the Google space of a meeting or an event, once (MeetProvisioner; meet.md §7.11).
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>

#include "meet/google_tokens.hpp"
#include "meet/meet_api.hpp"
#include "meet/meet_operation.hpp"
#include "meet/space_store.hpp"
#include "persistence/sql_session.hpp"
#include "portus/json.hpp"

namespace aedilis::meet {

struct SpaceRequest {
	SpaceOwner owner;
	std::string creator_id;	// the user who asks
	// The user whose account hosts a new space. Later attempts keep the first answer.
	std::function<std::optional<std::string>(persistence::SqlSession&)> choose_organizer;
	// Whether an attempt of somebody else is refused. GLab decides by itself who may go on with its events.
	bool is_creator_only = false;
	// Whether the creator must have connected a Google account. Without one the host is alone in the space.
	bool needs_creator_account = false;
	MeetOperation operation;
};

// Google makes another space for each request, so the intention is stored before Google is asked, and a space whose
// fate is unknown is never asked for again. All routes share one object. Thread-safety: thread-safe, if the objects
// it was given are.
class SpaceProvisioner {
public:
	// No pointer may be null.
	SpaceProvisioner(std::shared_ptr<persistence::SqlSession> database, std::shared_ptr<GoogleTokens> tokens,
		MeetApi api);

	// Make the space and set it up, or go on where an earlier attempt stopped. Returns space_json, which is ready.
	// Throws MeetingRefusal, persistence::DatabaseError and what operation.assert_current throws.
	[[nodiscard]] portus::Json ensure_space(const SpaceRequest& request);

private:
	// One request at a time works on a space.
	class Claim;

	[[nodiscard]] portus::Json advance(const SpaceRequest& request) const;
	[[nodiscard]] std::string organizer_of(const std::optional<StoredSpace>& space, const SpaceRequest& request) const;
	[[nodiscard]] std::string make_space(const SpaceRequest& request, const std::string& organizer_id,
		const std::string& token) const;

	std::shared_ptr<persistence::SqlSession> database_;
	std::shared_ptr<GoogleTokens> tokens_;
	MeetApi api_;
	std::mutex mutex_;
	std::set<SpaceOwner> claimed_;
};

}
