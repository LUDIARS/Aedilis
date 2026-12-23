#include "booking_access/booking_group.hpp"

#include <algorithm>

namespace aedilis::booking_access {

namespace {

constexpr std::string_view kOrganization = "organization";
constexpr std::string_view kTeam = "team";

}

std::string_view to_text(GroupKind kind) noexcept {
	return kind == GroupKind::Organization ? kOrganization : kTeam;
}

std::optional<GroupKind> group_kind_from(std::string_view text) noexcept {
	if (text == kOrganization) return GroupKind::Organization;
	if (text == kTeam) return GroupKind::Team;
	return std::nullopt;
}

const BookingGroup* BookingPrincipal::find_group(GroupKind kind, std::string_view id) const noexcept {
	const auto found = std::ranges::find_if(groups,
		[kind, id](const BookingGroup& group) { return group.kind == kind && group.id == id; });
	return found == groups.end() ? nullptr : &*found;
}

}
