// What the GPS check-in asks before the photo is received (checkin.md §2.3, §9.5).
#include "checkin/gps_admission.hpp"

#include <memory>
#include <optional>
#include <string>

#include "support/login.hpp"
#include "support/test.hpp"

namespace {

using aedilis::testing::Login;

portus::RequestContext request(const std::string& path, const std::string& authorization = {}) {
	portus::RequestContext ctx;
	ctx.method = "POST";
	ctx.route = std::make_shared<const portus::RouteDef>("POST", path,
		[](portus::RequestContext&) { return portus::Reply(200); });
	if (!authorization.empty()) ctx.headers.add("authorization", authorization);
	return ctx;
}

// The status of the refusal, 0 when the request may go on.
int refusal_of(const aedilis::http::Admission& admission, portus::RequestContext ctx) {
	const std::optional<portus::Reply> refusal = admission(ctx);
	return refusal ? refusal->status : 0;
}

}

AEDILIS_TEST(gps_admission_needs_a_login) {
	const Login login;
	const aedilis::http::Admission admission = aedilis::checkin::gps_admission(login.verifier);
	CHECK(refusal_of(admission, request(aedilis::checkin::kGpsCheckinPath)) == 401);
	CHECK(refusal_of(admission, request(aedilis::checkin::kGpsCheckinPath, "Bearer v4.public.unknown")) == 401);
	CHECK(refusal_of(admission, request(aedilis::checkin::kGpsCheckinPath, login.authorization("alice"))) == 0);
}

AEDILIS_TEST(gps_admission_allows_five_attempts_a_minute) {
	const Login login;
	const aedilis::http::Admission admission = aedilis::checkin::gps_admission(login.verifier);
	const portus::RequestContext alice = request(aedilis::checkin::kGpsCheckinPath, login.authorization("alice"));
	for (int i = 0; i < 5; ++i) CHECK(refusal_of(admission, alice) == 0);
	portus::RequestContext sixth = alice;
	const std::optional<portus::Reply> refusal = admission(sixth);
	CHECK(refusal && refusal->status == 429);
	CHECK(refusal && refusal->body == R"({"error":"rate_limited"})");
	CHECK(refusal_of(admission, request(aedilis::checkin::kGpsCheckinPath, login.authorization("bob"))) == 0);
}

AEDILIS_TEST(gps_admission_does_not_care_about_other_routes) {
	const Login login;
	const aedilis::http::Admission admission = aedilis::checkin::gps_admission(login.verifier);
	for (int i = 0; i < 6; ++i) CHECK(refusal_of(admission, request("/api/checkin/verify")) == 0);
	portus::RequestContext unmatched;
	CHECK(!admission(unmatched));
}
