#pragma once
// The groups a booking can be limited to, and the caller a booking decision is made for (auth.md §2.3.6).
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aedilis::booking_access {

enum class GroupKind {
	Organization,
	Team,
};

// "organization" or "team", as stored and sent.
[[nodiscard]] std::string_view to_text(GroupKind kind) noexcept;
[[nodiscard]] std::optional<GroupKind> group_kind_from(std::string_view text) noexcept;

struct BookingGroup {
	GroupKind kind = GroupKind::Organization;
	std::string id;
	std::string name;
	// GLab's claim that the caller represents the organization (Cernere organization `owner`). Only ever true for
	// an organization inside a verified assertion.
	bool is_representative = false;

	[[nodiscard]] bool operator==(const BookingGroup&) const = default;
};

struct BookingPrincipal {
	std::optional<std::string> user_id;	// nullopt for an anonymous visitor
	std::vector<BookingGroup> groups;
	bool is_from_glab = false;	// the request carried a verified GLab assertion

	// The caller's group with this kind and ID, or nullptr. The name is not compared.
	[[nodiscard]] const BookingGroup* find_group(GroupKind kind, std::string_view id) const noexcept;
};

}
