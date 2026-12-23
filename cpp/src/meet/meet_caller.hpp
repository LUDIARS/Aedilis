#pragma once
// Who a request to managed Meet comes from.
#include <optional>
#include <string_view>
#include <vector>

#include "auth/auth_identity.hpp"
#include "booking_access/booking_group.hpp"

namespace aedilis::meet {

struct MeetCaller {
	auth::AuthIdentity identity;
	// The groups that GLab signed for the caller. nullopt when the request did not come through GLab.
	std::optional<std::vector<booking_access::BookingGroup>> glab_groups;

	[[nodiscard]] bool is_from_glab() const noexcept { return glab_groups.has_value(); }

	// Whether GLab says that the caller belongs to the organization, and that they represent it.
	[[nodiscard]] bool is_member_of(std::string_view organization_id) const noexcept {
		return find_organization(organization_id) != nullptr;
	}
	[[nodiscard]] bool represents(std::string_view organization_id) const noexcept {
		const booking_access::BookingGroup* const group = find_organization(organization_id);
		return group && group->is_representative;
	}

private:
	[[nodiscard]] const booking_access::BookingGroup* find_organization(std::string_view id) const noexcept {
		if (!glab_groups) return nullptr;
		for (const booking_access::BookingGroup& group : *glab_groups) {
			if (group.kind == booking_access::GroupKind::Organization && group.id == id) return &group;
		}
		return nullptr;
	}
};

}
