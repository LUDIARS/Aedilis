#pragma once
// Who a meeting request acts as (Actor in server/meetings/types.ts; meetings-session.md §7.6).
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "booking_access/booking_group.hpp"

namespace aedilis::meetings {

// The owner of meetings and answers: a Cernere user, or a browser or Discord participant without one.
struct MeetingIdentity {
	std::string id;
	std::optional<std::string> user_id;	// Cernere's sub
	bool wants_notices = false;

	[[nodiscard]] bool operator==(const MeetingIdentity&) const = default;
};

struct MeetingActor {
	// Every identity the caller may act as. New meetings and answers belong to the first one.
	std::vector<MeetingIdentity> identities;
	booking_access::BookingPrincipal principal;	// user_id is empty for a guest
	std::optional<std::string> discord_name;	// set for a participant who came through Discord

	[[nodiscard]] const std::optional<std::string>& user_id() const noexcept { return principal.user_id; }
	// nullptr while the caller has no identity yet.
	[[nodiscard]] const MeetingIdentity* current() const noexcept {
		return identities.empty() ? nullptr : &identities.front();
	}
	[[nodiscard]] bool owns(std::string_view owner_id) const noexcept {
		for (const MeetingIdentity& identity : identities) {
			if (identity.id == owner_id) return true;
		}
		return false;
	}
};

}
