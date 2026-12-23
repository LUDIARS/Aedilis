#pragma once
// What somebody connects a Google account for (MeetAuthorizationTarget; meet.md §7.4, §7.7).
#include <optional>
#include <string>
#include <string_view>

#include "portus/json.hpp"

namespace aedilis::meet {

enum class GoogleRole {
	Creator,	// to take part as a co-host in the spaces they ask for
	Organizer,	// to host the spaces of others
};

// "creator" or "organizer".
[[nodiscard]] std::string_view to_text(GoogleRole role) noexcept;

struct AuthorizationTarget {
	GoogleRole role = GoogleRole::Creator;
	// Organizer only: host for this organization instead of for Aedilis.
	std::optional<std::string> organization_id;

	[[nodiscard]] bool operator==(const AuthorizationTarget&) const = default;
};

// meet_oauth_state.mode.
[[nodiscard]] std::string encode_target(const AuthorizationTarget& target);
[[nodiscard]] AuthorizationTarget decode_target(std::string_view text);

// The "mode" and "organizationId" of a request. Only GLab states who represents an organization, so only a request
// through GLab may name one. Throws MeetingRefusal (400).
[[nodiscard]] AuthorizationTarget read_target(const portus::Json& input, bool is_from_glab);

}
