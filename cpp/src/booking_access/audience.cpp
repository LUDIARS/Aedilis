#include "booking_access/audience.hpp"

#include <utility>

namespace aedilis::booking_access {

namespace {

constexpr std::string_view kPublic = "public";
constexpr std::string_view kInternal = "internal";
constexpr std::string_view kPrivate = "private";

Visibility requested_visibility(const portus::Json& input, const std::optional<BookingAudience>& current) {
	const portus::Json& value = input.at("visibility");
	if (value.is_null()) return current ? current->visibility : Visibility::Public;
	const std::optional<Visibility> visibility =
		value.is_string() ? visibility_from(value.as_string()) : std::nullopt;
	if (!visibility) throw InvalidAudience("invalid_visibility");
	return *visibility;
}

// The caller's own group with this kind and ID.
BookingGroup member_group(const BookingPrincipal& principal, std::optional<GroupKind> kind, std::string_view id) {
	const BookingGroup* const group = kind ? principal.find_group(*kind, id) : nullptr;
	if (!group) throw InvalidAudience("group_membership_required");
	return *group;
}

std::optional<BookingGroup> requested_group(const portus::Json& input, const BookingPrincipal& principal,
	const std::optional<BookingAudience>& current) {
	const portus::Json* const value = input.find("group");
	if (!value) {
		if (!current || !current->group) return std::nullopt;
		if (!principal.user_id) throw InvalidAudience("invalid_group");
		return member_group(principal, current->group->kind, current->group->id);
	}
	if (value->is_null()) return std::nullopt;
	const portus::Json* const kind = value->find("kind");
	const portus::Json* const id = value->find("id");
	if (!principal.user_id || !kind || !id) throw InvalidAudience("invalid_group");
	if (!kind->is_string() || !id->is_string()) throw InvalidAudience("group_membership_required");
	return member_group(principal, group_kind_from(kind->as_string()), id->as_string());
}

}

std::string_view to_text(Visibility visibility) noexcept {
	switch (visibility) {
	case Visibility::Public: return kPublic;
	case Visibility::Internal: return kInternal;
	case Visibility::Private: break;
	}
	return kPrivate;
}

std::optional<Visibility> visibility_from(std::string_view text) noexcept {
	if (text == kPublic) return Visibility::Public;
	if (text == kInternal) return Visibility::Internal;
	if (text == kPrivate) return Visibility::Private;
	return std::nullopt;
}

BookingAudience parse_audience(const portus::Json& input, const BookingPrincipal& principal,
	const std::optional<BookingAudience>& current) {
	BookingAudience audience;
	audience.visibility = requested_visibility(input, current);
	audience.group = requested_group(input, principal, current);
	if (audience.visibility != Visibility::Public && !principal.user_id) throw InvalidAudience("login_required");
	if (audience.visibility == Visibility::Internal && !audience.group) {
		throw InvalidAudience("internal_group_required");
	}
	return audience;
}

void add_audience(portus::Json& booking, const BookingAudience& audience) {
	booking.set("visibility", to_text(audience.visibility));
	portus::Json group;
	if (audience.group) {
		group = portus::Json::object({
			{"kind", to_text(audience.group->kind)},
			{"id", audience.group->id},
			{"name", audience.group->name},
		});
	}
	booking.set("group", std::move(group));
}

bool can_read_booking(const BookingAudience& audience, const BookingPrincipal& principal, bool is_owner) {
	if (is_owner || audience.visibility == Visibility::Public) return true;
	if (!principal.user_id || audience.visibility == Visibility::Private || !audience.group) return false;
	return principal.find_group(audience.group->kind, audience.group->id) != nullptr;
}

}
