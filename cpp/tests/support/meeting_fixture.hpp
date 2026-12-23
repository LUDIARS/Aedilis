#pragma once
// The meeting API over in-memory tables, with a Cernere that signs everybody in: the code of the exchange is the
// user's ID. The service is https://ae.example and its master has one facility, "room" ("Meeting room").
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "meetings/meeting_services.hpp"
#include "portus/http.hpp"
#include "support/fake_authority.hpp"
#include "support/login.hpp"
#include "support/meeting_tables.hpp"
#include "support/memory_log_sink.hpp"

namespace aedilis::testing {

inline constexpr const char* kMeetingOrigin = "https://ae.example";

struct MeetingCall {
	std::string method = "GET";
	std::string path;				// after "/api/meetings"
	std::string body = "{}";		// not sent with a GET or HEAD
	portus::HeaderList headers;		// these replace what our own pages send under the same name
};

class MeetingFixture {
public:
	MeetingFixture();
	MeetingFixture(const MeetingFixture&) = delete;	// the services refer to this object
	MeetingFixture& operator=(const MeetingFixture&) = delete;

	// The answer of the routes. A path that is not in the table is a failed check.
	portus::Reply send(const MeetingCall& call);
	// The same for a request that GLab signed for the user.
	portus::Reply send_from_glab(const std::string& user_id, MeetingCall call);

	std::shared_ptr<MeetingTables> tables = std::make_shared<MeetingTables>();
	std::shared_ptr<MemoryLogSink> log = std::make_shared<MemoryLogSink>();
	FakeAuthority authority;
	Login login;
	std::vector<std::string> exchanged_codes;
	std::shared_ptr<meetings::MeetingServices> services;
};

// A browser on the meeting pages: it keeps the cookies it gets and sends all of them with every request.
class MeetingBrowser {
public:
	explicit MeetingBrowser(MeetingFixture& service) : service_(service) {}

	portus::Reply get(const std::string& path) { return send({.path = path}); }
	portus::Reply send(const std::string& method, const std::string& path, const portus::Json& body) {
		return send({.method = method, .path = path, .body = body.dump()});
	}
	portus::Reply send(MeetingCall call);
	void log_in(const std::string& user_id);
	// Create a meeting and return its ID.
	std::string create_meeting(const portus::Json& body);

	std::map<std::string, std::string, std::less<>> cookies;

private:
	void keep(const portus::Reply& reply);

	MeetingFixture& service_;
};

// Every value of the header, in order.
[[nodiscard]] std::vector<std::string> header_values(const portus::Reply& reply, std::string_view name);
// The Set-Cookie header for this cookie, or "".
[[nodiscard]] std::string set_cookie(const portus::Reply& reply, std::string_view cookie);
[[nodiscard]] portus::Json json_of(const portus::Reply& reply);
// The sentence of a refusal, or "".
[[nodiscard]] std::string error_of(const portus::Reply& reply);

}
