// The cookies of the meeting pages (meetings-session.md §2.4).
#include "meetings/meeting_cookies.hpp"

#include <stdexcept>
#include <string>

#include "support/test.hpp"

using namespace aedilis::meetings;

AEDILIS_TEST(an_empty_cookie_is_none) {
	portus::Headers headers;
	headers.add("cookie", "aedilis_meeting_device=; __Host-aedilis_login_nonce=nonce");
	CHECK(!read_cookie(headers, kDeviceCookie));
	CHECK(read_cookie(headers, kLoginNonceCookie) == "nonce");
	CHECK(!read_cookie(headers, kSessionCookie));
}

AEDILIS_TEST(login_cookies_belong_to_the_whole_site) {
	const std::string session = session_cookie("id", 600).second;
	const std::string nonce = login_nonce_cookie("nonce").second;
	CHECK(session.starts_with("__Host-aedilis_meeting_session=id; "));
	CHECK(nonce.starts_with("__Host-aedilis_login_nonce=nonce; "));
	for (const char* const attribute : {"Path=/", "HttpOnly", "Secure", "SameSite=Strict"}) {
		CHECK(session.contains(attribute));
		CHECK(nonce.contains(attribute));
	}
	CHECK(session.contains("Max-Age=600"));
	CHECK(nonce.contains("Max-Age=300"));
	CHECK(expired_session_cookie().second.contains("Max-Age=0"));
	CHECK(expired_login_nonce_cookie().second.contains("Max-Age=0"));
}

AEDILIS_TEST(a_discord_cookie_belongs_to_one_meeting) {
	CHECK(discord_cookie("value", "one", true).second.contains("Path=/api/meetings/one"));
	CHECK(expired_discord_cookie("one", false).second.contains("Path=/api/meetings/one"));
	bool is_refused = false;
	try {
		static_cast<void>(expired_discord_cookie("one; Domain=example", true));
	} catch (const std::invalid_argument&) {
		is_refused = true;
	}
	CHECK(is_refused);
}
