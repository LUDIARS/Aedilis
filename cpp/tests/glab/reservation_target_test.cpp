// Facilities and reservations through GLab (test/glab-reservation-target.test.ts; glab.md §9.1).
#include "glab/reservation_target.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "reservation/reservation.hpp"
#include "support/glab_fixture.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using aedilis::booking_access::BookingGroup;
using aedilis::booking_access::GroupKind;
using aedilis::booking_access::Visibility;
using portus::Json;

const Json kGroup = Json::object({{"kind", "team"}, {"id", "one-team"}, {"name", "One team"}});
const Json kGroups = Json::array({kGroup});

const std::string kOwn = "00000000-0000-4000-8000-000000000001";
const std::string kOther = "00000000-0000-4000-8000-000000000002";
const std::string kInternal = "00000000-0000-4000-8000-000000000003";

void add_booking(GlabFixture& glab, const std::string& id, std::string owner, Visibility visibility) {
	constexpr std::int64_t kLength = 100;
	auto& rows = glab.tables->booking.rows;
	const std::int64_t start_at = 1000 * static_cast<std::int64_t>(rows.reservations.size() + 1);
	aedilis::reservation::Reservation booking;
	booking.id = id;
	booking.facility_id = "room";
	booking.owner_user_id = std::move(owner);
	booking.time = {start_at, start_at + kLength};
	booking.purpose = "private purpose";
	booking.state = std::string(aedilis::reservation::kConfirmed);
	rows.reservations.push_back(std::move(booking));
	rows.audiences[id] = {visibility, std::nullopt};
	if (visibility == Visibility::Internal) rows.audiences[id].group = BookingGroup{GroupKind::Team, "one-team", "One team"};
}

std::vector<std::string> listed_ids(const portus::Reply& reply) {
	std::vector<std::string> ids;
	const Json answer = json_of(reply);
	for (const Json& item : answer.at("items").items()) ids.push_back(item.at("id").as_string());
	return ids;
}

Json booking_body() {
	return Json::object({
		{"facilityId", "room"},
		{"startAt", "2028-01-01T10:00:00Z"},
		{"endAt", "2028-01-01T11:00:00Z"},
		{"ownerUserId", "spoofed"},
		{"isAdmin", true},
		{"visibility", "internal"},
		{"group", kGroup},
	});
}

}

AEDILIS_TEST(glab_reads_the_facilities) {
	GlabFixture glab;
	const std::vector<std::string> not_kept = {"private, no-store"};
	const std::vector<std::string> only_room = {"room"};
	const portus::Reply list = glab.send("facility.list", "member", {.path = "/facilities"});
	CHECK(list.status == 200);
	CHECK(header_values(list, "Cache-Control") == not_kept);
	CHECK(listed_ids(list) == only_room);
	const portus::Reply one = glab.send("facility.read", "member", {.path = "/facilities/room"});
	CHECK(one.status == 200);
	CHECK(json_of(one).at("facility").at("name").as_string() == "Room");
	const portus::Reply missing = glab.send("facility.read", "member", {.path = "/facilities/other"});
	CHECK(missing.status == 404);
	CHECK(header_values(missing, "Cache-Control") == not_kept);
	const portus::Reply capabilities =
		glab.send("reservation.capabilities", "member", {.path = "/reservations/capabilities"});
	CHECK(capabilities.status == 200);
	CHECK(capabilities.body == R"({"groupContextVersion":1})");
	CHECK(header_values(capabilities, "Cache-Control") == not_kept);
	CHECK(glab.authority.asked == 4);
}

AEDILIS_TEST(glab_gets_no_details_of_a_failed_facility) {
	GlabFixture glab;
	glab.tables->failing_text = "facility_cache";
	const portus::Reply failed = glab.send("facility.list", "member", {.path = "/facilities"});
	CHECK(failed.status == 500);
	CHECK(failed.body == "Internal Server Error");
	glab.tables->failing_text = "";
	glab.room->on_lookup = [&glab] { glab.disconnect(); };
	CHECK(glab.send("facility.read", "member", {.path = "/facilities/room"}).status == 500);
	CHECK(glab.tables->booking.rows.facilities.empty());
}

AEDILIS_TEST(glab_lists_what_its_user_may_see_now) {
	GlabFixture glab;
	add_booking(glab, kOwn, "member", Visibility::Private);
	add_booking(glab, kOther, "other", Visibility::Private);
	add_booking(glab, kInternal, "other", Visibility::Internal);
	const std::vector<std::string> own_and_internal = {kOwn, kInternal};
	const std::vector<std::string> only_own = {kOwn};
	const auto list = [&glab](const Json& groups) {
		const portus::Reply reply = glab.send("reservations.list", "member", {.path = "/reservations"}, groups);
		CHECK(reply.status == 200);
		std::vector<std::string> ids = listed_ids(reply);
		std::ranges::sort(ids);
		return ids;
	};
	CHECK(list(kGroups) == own_and_internal);
	CHECK(list(Json::array()) == only_own);
	glab.tables->booking.rows.audiences[kInternal] = {Visibility::Private, std::nullopt};
	CHECK(list(kGroups) == only_own);
}

AEDILIS_TEST(glab_cancels_only_what_its_user_may_cancel_here) {
	GlabFixture glab;
	add_booking(glab, kOther, "other", Visibility::Private);
	const ApiCall call{.method = "DELETE", .path = "/reservations/" + kOther, .body = ""};
	const portus::Reply refused = glab.send("reservations.delete", "member", call);
	CHECK(refused.status == 403);
	CHECK(refused.body == R"({"error":"forbidden","code":"owner or admin only"})");
	CHECK(glab.tables->booking.stored(kOther).state == aedilis::reservation::kConfirmed);
	glab.services->admin_ids.insert("member");
	const portus::Reply cancelled = glab.send("reservations.delete", "member", call);
	CHECK(cancelled.status == 200);
	CHECK(cancelled.body == R"({"reservation":{"id":")" + kOther + R"(","state":"cancelled"}})");
}

AEDILIS_TEST(glab_books_for_its_user_by_the_rules_of_everybody) {
	GlabFixture glab;
	const ApiCall booking{.method = "POST", .path = "/reservations", .body = booking_body().dump()};
	const portus::Reply created = glab.send("reservations.create", "member", booking, kGroups);
	CHECK(created.status == 201);
	const Json answer = json_of(created);
	const Json& reservation = answer.at("reservation");
	CHECK(reservation.at("owner_user_id").as_string() == "member");
	CHECK(reservation.at("visibility").as_string() == "internal");
	const std::string id = reservation.at("id").as_string();

	const Json change = Json::object({{"purpose", "Revised"}, {"visibility", "private"}, {"group", Json()}});
	CHECK(glab.send("reservations.update", "member",
		{.method = "PATCH", .path = "/reservations/" + id, .body = change.dump()}, kGroups).status == 200);
	CHECK(glab.tables->booking.stored(id).purpose == "Revised");

	const portus::Reply conflict = glab.send("reservations.create", "member", booking, kGroups);
	CHECK(conflict.status == 409);
	CHECK(conflict.body == R"({"error":"reservation_conflict","code":"RESERVATION_CONFLICT"})");
	const std::vector<std::string> only_this = {id};
	CHECK(listed_ids(glab.send("reservations.own", "member", {.path = "/reservations/mine?userId=another"}))
		== only_this);
}

AEDILIS_TEST(glab_books_nothing_after_it_has_gone) {
	GlabFixture glab;
	glab.room->on_lookup = [&glab] { glab.disconnect(); };
	const portus::Reply reply = glab.send("reservations.create", "member",
		{.method = "POST", .path = "/reservations", .body = booking_body().dump()}, kGroups);
	CHECK(reply.status == 503);
	CHECK(error_of(reply) == "booking_access_unavailable");
	CHECK(glab.tables->booking.rows.reservations.empty());
}

// Cernere's approval says nothing about the groups; only GLab's signature does.
AEDILIS_TEST(a_delegation_does_not_replace_the_signature_of_the_groups) {
	GlabFixture glab;
	add_booking(glab, kInternal, "other", Visibility::Internal);
	glab.services->reservations.context_secret = std::string(32, 'x');
	const portus::Reply reply = glab.send("reservations.list", "member", {.path = "/reservations"}, kGroups);
	CHECK(reply.status == 503);
	CHECK(!reply.body.contains("private purpose"));
	CHECK(glab.authority.asked == 1);
}
