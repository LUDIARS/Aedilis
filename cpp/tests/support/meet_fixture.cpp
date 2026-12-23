#include "support/meet_fixture.hpp"

#include <string_view>
#include <utility>

#include "meet/meet_routes.hpp"
#include "support/booking_assertion.hpp"

namespace aedilis::testing {

namespace {

constexpr std::string_view kMeetPath = "/api/meet";

}

portus::Json organization(const std::string& id, const std::string& name, bool is_representative) {
	portus::Json group = portus::Json::object({{"kind", "organization"}, {"id", id}, {"name", name}});
	if (is_representative) group.set("representative", true);
	return group;
}

MeetFixture::MeetFixture() {
	meet::MeetConfig config;
	config.client_id = "client";
	config.client_secret = "client-secret";
	config.public_origin = kPageOrigin;
	config.glab_redirect_uris = {kGlabRedirectUri};
	services = meet::make_meet_services({
		.database = tables,
		.tokens = login.verifier,
		.booking_context_secret = std::string(kContextSecret),
		.config = std::move(config),
		.ask_cernere = vault.function(),
		.call_google = google.function(),
		.log = portus::Logger("app", portus::LogLevel::Info, {log}),
	});
}

portus::Reply MeetFixture::send(const std::string& user_id, ApiCall call) {
	if (!user_id.empty()) call.headers.emplace_back("authorization", authorization(user_id));
	return send_call(meet::meet_routes(services), kMeetPath, call);
}

portus::Reply MeetFixture::send_from_glab(const std::string& user_id, const portus::Json& groups, ApiCall call) {
	return send("", signed_by_glab(std::move(call), kMeetPath, user_id, groups, authorization(user_id)));
}

void MeetFixture::add_meeting(const std::string& id, const std::string& user_id) {
	tables->rows.identities.push_back({.id = "identity of " + id, .user_id = user_id});
	StoredMeeting meeting;
	meeting.id = id;
	meeting.owner_id = "identity of " + id;
	meeting.state = meetings::kMeetingOpen;
	meeting.is_online_allowed = true;
	tables->rows.meetings.push_back(std::move(meeting));
}

std::string MeetFixture::authorization(const std::string& user_id) const {
	return login.authorization(user_id, {}, "aedilis");
}

std::string query_value(const std::string& url, const std::string& name) {
	return portus::first_query_value(url, name).value_or("");
}

}
