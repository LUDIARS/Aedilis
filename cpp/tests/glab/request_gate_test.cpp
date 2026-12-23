// What every request of GLab has to bring (glab.md §2.2, §7.5, §7.6).
#include "glab/request_gate.hpp"

#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "support/glab_fixture.hpp"
#include "support/meeting_samples.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;

const std::vector<std::string> kPrivate = {"private, no-store"};

bool is_refused(const portus::Reply& reply, int status, std::string_view error) {
	return reply.status == status && error_of(reply) == error && header_values(reply, "Cache-Control") == kPrivate;
}

bool is_unproven(const portus::Reply& reply) {
	return is_refused(reply, 401, "scoped_delegation_required");
}

bool is_unconfirmed(const portus::Reply& reply) {
	return is_refused(reply, 503, "current_delegation_unconfirmed");
}

ApiCall with_header(ApiCall call, std::string name, std::string value) {
	call = without_header(std::move(call), name);
	call.headers.emplace_back(std::move(name), std::move(value));
	return call;
}

}

AEDILIS_TEST(glab_request_without_a_delegation_never_reaches_cernere) {
	GlabFixture glab;
	const ApiCall call = glab.prepare("facility.list", "member", {.path = "/facilities"});
	CHECK(is_unproven(glab.deliver({.path = "/facilities"})));
	CHECK(is_unproven(glab.deliver(without_header(call, "authorization"))));
	const std::string token(43, 'd');
	for (const std::string& authorization : {"Bearer " + token, "cernere-delegation " + token,
			 "Cernere-Delegation " + token + "d", "Cernere-Delegation  " + token, std::string("Cernere-Delegation ")}) {
		CHECK(is_unproven(glab.deliver(with_header(call, "authorization", authorization))));
	}
	CHECK(is_unproven(glab.deliver(without_header(call, "x-cernere-request-id"))));
	CHECK(is_unproven(glab.deliver(with_header(call, "x-cernere-request-id", "one, two"))));
	CHECK(is_unproven(glab.deliver(with_header(call, "x-cernere-request-id", std::string(129, 'r')))));
	CHECK(is_unproven(glab.deliver(with_header(call, "cookie", "cernere_token=old"))));
	CHECK(glab.authority.asked == 0);
	CHECK(glab.deliver(call).status == 200);
	CHECK(glab.authority.asked == 1);
}

AEDILIS_TEST(glab_request_for_a_meeting_needs_the_signed_groups) {
	GlabFixture glab;
	const ApiCall meetings = glab.prepare("meetings.list.read", "member", {.path = "/meetings"});
	const ApiCall status = glab.prepare("meet.status.read", "member", {.path = "/meet/status"});
	CHECK(is_unproven(glab.deliver(without_header(meetings, "x-glab-booking-context"))));
	CHECK(is_unproven(glab.deliver(without_header(status, "x-glab-booking-context"))));
	CHECK(glab.authority.asked == 0);
}

// The router takes any text for an ID.
AEDILIS_TEST(glab_request_with_a_malformed_id_is_for_no_operation) {
	GlabFixture glab;
	for (const char* const path : {"/meetings/not-an-id", "/meet/not-an-id"}) {
		CHECK(is_refused(glab.deliver({.path = path}), 403, "unclassified_glab_operation"));
	}
	CHECK(glab.authority.asked == 0);
}

AEDILIS_TEST(a_delegation_is_good_for_one_request) {
	GlabFixture glab;
	const ApiCall call = glab.prepare("facility.list", "member", {.path = "/facilities"});
	CHECK(glab.deliver(call).status == 200);
	CHECK(is_unconfirmed(glab.deliver(call)));
	CHECK(glab.authority.asked == 2);
	CHECK(glab.log->records().back().msg == "[glab] delegation not confirmed CompositeError");
}

AEDILIS_TEST(a_delegation_is_bound_to_the_exact_request) {
	GlabFixture glab;
	const auto prepared = [&glab] {
		return glab.prepare("reservations.create", "member",
			{.method = "POST", .path = "/reservations", .body = R"({"facilityId":"room"})"});
	};
	ApiCall other_body = prepared();
	other_body.body += " ";
	ApiCall other_query = prepared();
	other_query.path += "?x=1";
	for (const ApiCall& call : {other_body, other_query, without_header(prepared(), "x-glab-booking-context"),
			 with_header(prepared(), "content-type", "text/plain"),
			 with_header(prepared(), "x-cernere-request-id", "request-of-somebody")}) {
		CHECK(is_unconfirmed(glab.deliver(call)));
	}
	// The action is the one of the path, whatever GLab asked Cernere for.
	CHECK(is_unconfirmed(glab.send("reservations.list", "member", {.path = "/facilities"})));
	CHECK(glab.tables->booking.rows.reservations.empty());
}

AEDILIS_TEST(glab_is_the_only_source_of_delegations) {
	GlabFixture glab;
	glab.authority.source_project = "another-service";
	CHECK(is_unconfirmed(glab.send("facility.list", "member", {.path = "/facilities"})));
	glab.authority.source_project = "glab";
	CHECK(is_unconfirmed(glab.send("facility.list", " ", {.path = "/facilities"})));
	CHECK(glab.tables->booking.rows.facilities.empty());
}

AEDILIS_TEST(a_failure_of_cernere_is_not_shown) {
	GlabFixture glab;
	glab.authority.before_answer = [] { throw std::runtime_error("private authority detail"); };
	const portus::Reply reply = glab.send("meetings.create", "member",
		{.method = "POST", .path = "/meetings", .body = meeting_body().dump()});
	CHECK(is_unconfirmed(reply));
	CHECK(!reply.body.contains("private authority"));
	CHECK(glab.log->records().back().msg == "[glab] delegation not confirmed Error");
	CHECK(glab.tables->rows.meetings.empty());
}

AEDILIS_TEST(nothing_is_done_for_glab_after_it_has_gone) {
	GlabFixture glab;
	glab.authority.before_answer = [&glab] { glab.disconnect(); };
	CHECK(is_unconfirmed(glab.send("facility.list", "member", {.path = "/facilities"})));
	CHECK(glab.tables->booking.rows.facilities.empty());
}
