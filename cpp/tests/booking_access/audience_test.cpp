// Who a booking is for and who may read it (auth.md §7.4–§7.5, §9.2).
#include "booking_access/audience.hpp"

#include <optional>
#include <string_view>
#include <utility>

#include "support/test.hpp"

namespace {

using namespace aedilis::booking_access;
using portus::Json;

const BookingGroup kTeam{GroupKind::Team, "project-a", "制作A"};
const BookingPrincipal kMember{.user_id = "member", .groups = {kTeam}, .is_from_glab = false};
const BookingPrincipal kStranger{.user_id = "stranger", .groups = {}, .is_from_glab = false};
const BookingPrincipal kAnonymous{};

Json group_input(std::string_view id = "project-a", std::string_view name = "制作A") {
	return Json::object({{"kind", "team"}, {"id", id}, {"name", name}});
}

Json input(std::string_view visibility) {
	return Json::object({{"visibility", visibility}});
}

Json input(std::string_view visibility, Json group) {
	return Json::object({{"visibility", visibility}, {"group", std::move(group)}});
}

}

AEDILIS_TEST(audience_takes_the_group_name_from_the_verified_groups) {
	const BookingAudience audience = parse_audience(input("internal", group_input("project-a", "spoofed")), kMember);
	CHECK(audience == (BookingAudience{Visibility::Internal, kTeam}));
}

AEDILIS_TEST(audience_the_caller_may_not_choose_is_refused) {
	CHECK_THROWS_MESSAGE(parse_audience(input("internal", group_input()), kStranger), InvalidAudience,
		"group_membership_required");
	CHECK_THROWS_MESSAGE(parse_audience(input("internal"), kMember), InvalidAudience, "internal_group_required");
	CHECK_THROWS_MESSAGE(parse_audience(input("private"), kAnonymous), InvalidAudience, "login_required");
	CHECK_THROWS_MESSAGE(parse_audience(input("public", group_input()), kAnonymous), InvalidAudience, "invalid_group");
	CHECK_THROWS_MESSAGE(parse_audience(input("public", "project-a"), kMember), InvalidAudience, "invalid_group");
	CHECK_THROWS_MESSAGE(parse_audience(input("secret"), kMember), InvalidAudience, "invalid_visibility");
	CHECK_THROWS_MESSAGE(parse_audience(Json::object({{"visibility", 1}}), kMember), InvalidAudience,
		"invalid_visibility");
}

AEDILIS_TEST(audience_keeps_the_current_values_that_are_not_given) {
	const BookingAudience current{Visibility::Internal, kTeam};
	CHECK(parse_audience(Json::object(), kAnonymous) == BookingAudience{});
	CHECK(parse_audience(Json::object(), kMember, current) == current);
	CHECK(parse_audience(input("private"), kMember, current) == (BookingAudience{Visibility::Private, kTeam}));
	CHECK(parse_audience(input("private", Json()), kMember, current)
		== (BookingAudience{Visibility::Private, std::nullopt}));
	// A group that the caller has left cannot be kept.
	CHECK_THROWS_MESSAGE(parse_audience(Json::object(), kStranger, current), InvalidAudience,
		"group_membership_required");
}

AEDILIS_TEST(booking_is_readable_for_its_audience) {
	const auto with_visibility = [](Visibility visibility) { return BookingAudience{visibility, kTeam}; };
	const BookingPrincipal member_without_groups{.user_id = "member", .groups = {}, .is_from_glab = false};
	CHECK(can_read_booking(with_visibility(Visibility::Internal), kMember, false));
	CHECK(!can_read_booking(with_visibility(Visibility::Internal), member_without_groups, false));
	CHECK(!can_read_booking(with_visibility(Visibility::Internal), kAnonymous, false));
	CHECK(!can_read_booking(with_visibility(Visibility::Private), kMember, false));
	CHECK(can_read_booking(with_visibility(Visibility::Private), kStranger, true));
	CHECK(can_read_booking(with_visibility(Visibility::Public), kAnonymous, false));
}
