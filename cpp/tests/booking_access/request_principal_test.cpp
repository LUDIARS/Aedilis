// Which identity counts on which path, and the groups of a GLab request (auth.md §2.3.3, §2.3.6, §9.4).
#include "booking_access/request_principal.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "booking_access/booking_context.hpp"
#include "portus/crypto.hpp"
#include "support/booking_assertion.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::booking_access;
using aedilis::auth::AuthIdentity;
using aedilis::testing::kContextSecret;

constexpr std::int64_t kNow = 1000;

portus::RequestContext request(std::string method, std::string path, std::string query = {}) {
	portus::RequestContext ctx;
	ctx.method = std::move(method);
	ctx.target = path + query;
	ctx.path = std::move(path);
	return ctx;
}

// POST /api/reservations with body "{}" and the default assertion.
portus::RequestContext glab_request() {
	portus::RequestContext ctx = request("POST", "/api/reservations");
	ctx.body = "{}";
	ctx.headers.add(kBookingContextHeader,
		aedilis::testing::sign_booking_statement(aedilis::testing::booking_statement()));
	return ctx;
}

AuthIdentity identity(std::string user_id) {
	AuthIdentity result;
	result.user_id = std::move(user_id);
	result.role = "general";
	return result;
}

std::optional<AuthIdentity> booking_identity_of(const portus::RequestContext& ctx, const RouteIdentities& identities) {
	const aedilis::auth::TokenVerifier without_keys(std::make_shared<portus::PasetoKeyRing>(), "https://ae.example", {});
	return booking_identity(ctx, without_keys, identities);
}

bool is_refused(const portus::RequestContext& ctx, const std::optional<AuthIdentity>& caller,
	std::string_view secret = kContextSecret) {
	try {
		static_cast<void>(booking_principal(ctx, caller, secret, kNow));
	} catch (const InvalidBookingContext&) {
		return true;
	}
	return false;
}

}

AEDILIS_TEST(direct_meeting_requests_use_only_the_meeting_session) {
	const portus::RequestContext ctx = request("GET", "/api/meetings/private");
	CHECK(is_direct_meeting(ctx));
	CHECK(!booking_identity_of(ctx, {.authenticated = identity("generic"), .meeting = std::nullopt}));
	CHECK(booking_identity_of(ctx, {.authenticated = identity("generic"), .meeting = identity("scoped")})->user_id
		== "scoped");
}

AEDILIS_TEST(other_requests_use_the_authenticated_identity) {
	const portus::RequestContext meet = request("GET", "/api/meet/poll");
	CHECK(!is_direct_meeting(meet));
	CHECK(booking_identity_of(meet, {.authenticated = identity("generic"), .meeting = std::nullopt})->user_id
		== "generic");
	CHECK(!booking_identity_of(meet, {}));
	// A meeting request through GLab is not a direct one.
	portus::RequestContext glab = request("GET", "/api/meetings/one");
	glab.headers.add(kBookingContextHeader, "a.b");
	CHECK(!is_direct_meeting(glab));
}

AEDILIS_TEST(principal_without_an_assertion_has_no_groups) {
	const portus::RequestContext ctx = request("GET", "/api/reservations");
	const BookingPrincipal anonymous = booking_principal(ctx, std::nullopt, kContextSecret, kNow);
	CHECK(!anonymous.user_id && anonymous.groups.empty() && !anonymous.is_from_glab);
	const BookingPrincipal member = booking_principal(ctx, identity("member"), "", kNow);
	CHECK(member.user_id == "member" && member.groups.empty() && !member.is_from_glab);
}

AEDILIS_TEST(principal_takes_the_groups_of_a_valid_assertion) {
	const BookingPrincipal principal = booking_principal(glab_request(), identity("member"), kContextSecret, kNow);
	CHECK(principal.is_from_glab);
	CHECK(principal.find_group(GroupKind::Team, "project-a"));
	CHECK(!principal.find_group(GroupKind::Organization, "project-a"));
}

AEDILIS_TEST(assertion_that_does_not_fit_the_request_is_refused) {
	CHECK(is_refused(glab_request(), std::nullopt));
	CHECK(is_refused(glab_request(), identity("other")));
	CHECK(is_refused(glab_request(), identity("member"), ""));
	portus::RequestContext other_body = glab_request();
	other_body.body = "{} ";
	CHECK(is_refused(other_body, identity("member")));
}

AEDILIS_TEST(assertion_for_a_target_that_url_would_rewrite_is_refused) {
	portus::Json statement = aedilis::testing::booking_statement();
	statement.set("path", "/api/x/../reservations");
	portus::RequestContext ctx = request("POST", "/api/x/../reservations");
	ctx.body = "{}";
	ctx.headers.add(kBookingContextHeader, aedilis::testing::sign_booking_statement(statement));
	CHECK(is_refused(ctx, identity("member")));
}

AEDILIS_TEST(body_of_a_get_is_not_signed) {
	portus::Json statement = aedilis::testing::booking_statement();
	statement.set("method", "GET");
	statement.set("bodyHash", portus::hex(portus::sha256("")));
	portus::RequestContext ctx = request("GET", "/api/reservations");
	ctx.headers.add(kBookingContextHeader, aedilis::testing::sign_booking_statement(statement));
	CHECK(!is_refused(ctx, identity("member")));
}
