#pragma once
// Managed Meet over in-memory tables, with a Google that accepts everybody. The service is https://ae.example, its
// administrator is "admin", and GLab may get codes at kGlabRedirectUri.
#include <memory>
#include <string>

#include "meet/meet_services.hpp"
#include "portus/http.hpp"
#include "support/api_call.hpp"
#include "support/fake_google.hpp"
#include "support/google_token_vault.hpp"
#include "support/login.hpp"
#include "support/meeting_tables.hpp"
#include "support/memory_log_sink.hpp"

namespace aedilis::testing {

inline constexpr const char* kGlabRedirectUri = "https://glab.example/api/x/facility/meet/oauth/callback";

// An organization as GLab signs it.
[[nodiscard]] portus::Json organization(const std::string& id, const std::string& name, bool is_representative = false);

class MeetFixture {
public:
	MeetFixture();
	MeetFixture(const MeetFixture&) = delete;	// the services refer to this object
	MeetFixture& operator=(const MeetFixture&) = delete;

	// The answer to a person with a token of Aedilis; nobody is signed in when user_id is "". The path of a call is
	// the one after "/api/meet".
	portus::Reply send(const std::string& user_id, ApiCall call);
	portus::Reply get(const std::string& user_id, const std::string& path) { return send(user_id, {.path = path}); }
	portus::Reply post(const std::string& user_id, const std::string& path, const portus::Json& body) {
		return send(user_id, {.method = "POST", .path = path, .body = body.dump()});
	}
	// The same for a request that GLab signed. groups is an array.
	portus::Reply send_from_glab(const std::string& user_id, const portus::Json& groups, ApiCall call);
	portus::Reply post_from_glab(const std::string& user_id, const portus::Json& groups, const std::string& path,
		const portus::Json& body) {
		return send_from_glab(user_id, groups, {.method = "POST", .path = path, .body = body.dump()});
	}

	// Store an open, public meeting of the user with online participation.
	void add_meeting(const std::string& id, const std::string& user_id);

	std::shared_ptr<MeetingTables> tables = std::make_shared<MeetingTables>();
	std::shared_ptr<MemoryLogSink> log = std::make_shared<MemoryLogSink>();
	FakeGoogle google;
	GoogleTokenVault vault;
	Login login{auth::UserIds{"admin"}};
	std::shared_ptr<const meet::MeetServices> services;

private:
	[[nodiscard]] std::string authorization(const std::string& user_id) const;
};

// The value of a query parameter in an address, decoded, or "".
[[nodiscard]] std::string query_value(const std::string& url, const std::string& name);

}
