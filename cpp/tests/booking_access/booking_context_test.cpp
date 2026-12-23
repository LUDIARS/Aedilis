// The signed GLab context is accepted only for its own caller, request and time (auth.md §7.3, §9.2).
#include "booking_access/booking_context.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "support/booking_assertion.hpp"
#include "support/test.hpp"

namespace {

using aedilis::booking_access::BookingGroup;
using aedilis::booking_access::GroupKind;
using aedilis::booking_access::SignedRequest;
using aedilis::testing::booking_statement;
using aedilis::testing::kContextSecret;
using aedilis::testing::sign_booking_statement;
using portus::Json;

constexpr std::int64_t kNow = 1000;
constexpr SignedRequest kRequest{
	.user_id = "member", .method = "POST", .target = "/api/reservations", .body = "{}"};

bool is_refused(std::string_view assertion, const SignedRequest& request = kRequest,
	std::string_view secret = kContextSecret, std::int64_t now = kNow) {
	try {
		static_cast<void>(aedilis::booking_access::verify_booking_context(assertion, secret, request, now));
	} catch (const aedilis::booking_access::InvalidBookingContext&) {
		return true;
	}
	return false;
}

Json changed(std::string_view name, Json value) {
	Json statement = booking_statement();
	statement.set(std::string(name), std::move(value));
	return statement;
}

bool is_refused_with(std::string_view name, Json value) {
	return is_refused(sign_booking_statement(changed(name, std::move(value))));
}

Json group(std::string_view kind, std::string_view id, std::string_view name) {
	return Json::object({{"kind", kind}, {"id", id}, {"name", name}});
}

Json representative(std::string_view kind, Json value) {
	Json item = group(kind, "one", "One");
	item.set("representative", std::move(value));
	return Json::array({item});
}

}

AEDILIS_TEST(booking_context_gives_the_groups) {
	const auto groups = aedilis::booking_access::verify_booking_context(
		sign_booking_statement(booking_statement()), kContextSecret, kRequest, kNow);
	CHECK(groups == std::vector<BookingGroup>({{GroupKind::Team, "project-a", "制作A", false}}));
}

AEDILIS_TEST(booking_context_is_bound_to_the_request) {
	const std::string assertion = sign_booking_statement(booking_statement());
	CHECK(!is_refused(assertion));
	const auto refused_for = [&assertion](SignedRequest request) { return is_refused(assertion, request); };
	CHECK(refused_for({.user_id = "other", .method = "POST", .target = "/api/reservations", .body = "{}"}));
	CHECK(refused_for({.user_id = "", .method = "POST", .target = "/api/reservations", .body = "{}"}));
	CHECK(refused_for({.user_id = "member", .method = "GET", .target = "/api/reservations", .body = "{}"}));
	CHECK(refused_for({.user_id = "member", .method = "POST", .target = "/api/reservations?x=1", .body = "{}"}));
	CHECK(refused_for({.user_id = "member", .method = "POST", .target = "/api/reservations",
		.body = R"({"visibility":"public"})"}));
}

AEDILIS_TEST(booking_context_with_another_statement_is_refused) {
	CHECK(is_refused_with("version", 2));
	CHECK(is_refused_with("version", "1"));
	CHECK(is_refused_with("source", "other"));
	CHECK(is_refused_with("userId", "other"));
	CHECK(is_refused_with("method", "GET"));
	CHECK(is_refused_with("path", "/api/meetings"));
	CHECK(is_refused_with("expiresAt", 999));
	CHECK(is_refused_with("expiresAt", 1000));
	CHECK(is_refused_with("expiresAt", 90000));
	CHECK(is_refused_with("groups", Json()));
	CHECK(is_refused(sign_booking_statement(Json::array())));
}

AEDILIS_TEST(booking_context_with_a_broken_envelope_is_refused) {
	const std::string assertion = sign_booking_statement(booking_statement());
	CHECK(is_refused(""));
	CHECK(is_refused("."));
	CHECK(is_refused(assertion + "."));
	CHECK(is_refused(assertion.substr(0, assertion.find('.'))));
	CHECK(is_refused(assertion + "A"));
	CHECK(is_refused("A" + assertion));
	CHECK(is_refused(std::string(32769, 'A')));
	CHECK(is_refused(assertion, kRequest, std::string(kContextSecret) + "wrong"));
	// A secret of fewer than 32 bytes counts as unset.
	const std::string short_secret(31, 's');
	CHECK(is_refused(sign_booking_statement(booking_statement(), short_secret), kRequest, short_secret));
	CHECK(is_refused(sign_booking_statement(booking_statement(), ""), kRequest, ""));
}

AEDILIS_TEST(booking_context_with_one_bad_group_is_refused) {
	const auto refused_with_group = [](Json item) { return is_refused_with("groups", Json::array({std::move(item)})); };
	CHECK(refused_with_group(group("class", "one", "One")));
	CHECK(refused_with_group(group("team", "", "One")));
	CHECK(refused_with_group(group("team", "one", "")));
	CHECK(refused_with_group(group("team", std::string(201, 'i'), "One")));
	CHECK(refused_with_group(group("team", "one", std::string(301, 'n'))));
	CHECK(!refused_with_group(group("team", std::string(200, 'i'), std::string(300, 'n'))));
	CHECK(refused_with_group("team"));
	Json many = Json::array();
	for (int i = 0; i < 201; ++i) many.push_back(group("team", "one", "One"));
	CHECK(is_refused_with("groups", many));
}

AEDILIS_TEST(representative_is_only_for_organizations) {
	const auto groups = aedilis::booking_access::verify_booking_context(
		sign_booking_statement(changed("groups", representative("organization", true))), kContextSecret, kRequest, kNow);
	CHECK(groups == std::vector<BookingGroup>({{GroupKind::Organization, "one", "One", true}}));
	CHECK(is_refused_with("groups", representative("team", true)));
	CHECK(is_refused_with("groups", representative("organization", false)));
	CHECK(is_refused_with("groups", representative("organization", Json())));
}
