#pragma once
// Who may see a booking (policy.ts; auth.md §7.4–§7.5). Pure decisions; the stored form is in audience_store.hpp.
#include <optional>
#include <stdexcept>
#include <string_view>

#include "booking_access/booking_group.hpp"
#include "portus/json.hpp"

namespace aedilis::booking_access {

enum class Visibility {
	Public,
	Internal,	// the members of one group
	Private,	// the owner
};

// "public", "internal" or "private", as stored and sent.
[[nodiscard]] std::string_view to_text(Visibility visibility) noexcept;
[[nodiscard]] std::optional<Visibility> visibility_from(std::string_view text) noexcept;

struct BookingAudience {
	Visibility visibility = Visibility::Public;
	std::optional<BookingGroup> group;	// always set for Internal

	[[nodiscard]] bool operator==(const BookingAudience&) const = default;
};

// what() is one of Node's codes: invalid_visibility, invalid_group, group_membership_required, login_required,
// internal_group_required. The routers answer with their own wording.
class InvalidAudience : public std::runtime_error {
public:
	using std::runtime_error::runtime_error;
};

// The audience an input object asks for. A missing or null "visibility" keeps the current one (public for a new
// booking); a missing "group" keeps the current group and null removes it. The group must be one of the caller's,
// also when it is kept, and its name comes from the caller's verified groups. Throws InvalidAudience.
[[nodiscard]] BookingAudience parse_audience(const portus::Json& input, const BookingPrincipal& principal,
	const std::optional<BookingAudience>& current = std::nullopt);

// Append "visibility" and "group" (null, or kind, id and name) to the JSON form of a booking.
void add_audience(portus::Json& booking, const BookingAudience& audience);

[[nodiscard]] bool can_read_booking(const BookingAudience& audience, const BookingPrincipal& principal, bool is_owner);

}
