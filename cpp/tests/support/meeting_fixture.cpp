#include "support/meeting_fixture.hpp"

#include <string_view>
#include <utility>

#include "facility/local_facility_source.hpp"
#include "meetings/meeting_routes.hpp"
#include "support/booking_assertion.hpp"
#include "support/test.hpp"

namespace aedilis::testing {

namespace {

constexpr std::string_view kMeetingsPath = "/api/meetings";

}

MeetingFixture::MeetingFixture() {
	facility::Facility room;
	room.id = "room";
	room.name = "Meeting room";
	room.location = "2F";
	room.capacity = 8;

	meetings::MeetingServices out;
	out.database = tables;
	out.tokens = login.verifier;
	out.facilities = std::make_shared<const facility::LocalFacilitySource>(std::vector<facility::Facility>{room});
	out.booking_context_secret = std::string(kContextSecret);
	out.config.public_origin = kMeetingOrigin;
	out.config.is_https = true;
	out.sessions = std::make_shared<meetings::MeetingSessions>(
		[this](const std::string& code, const std::string&) {
			exchanged_codes.push_back(code);
			std::string token = "token-" + std::to_string(exchanged_codes.size());
			authority.add_grant(token, code);
			return cernere::ExchangeResult{std::move(token), {code, "Organizer", std::nullopt, "general"}};
		}, authority.function());
	out.rate = std::make_shared<meetings::RequestRate>();
	out.ask_cernere = [](std::string_view, std::string_view, const portus::Json&) -> portus::Json {
		throw cernere::ProjectRequestError("not connected");
	};
	out.ask_concordia = [](const std::string&, const portus::FetchRequest&) -> portus::FetchResponse {
		throw portus::FetchError("not connected");
	};
	out.log = portus::Logger("app", portus::LogLevel::Info, {log});
	services = std::make_shared<meetings::MeetingServices>(std::move(out));
}

portus::Reply MeetingFixture::send(const MeetingCall& call) {
	return send_call(meetings::meeting_routes(services), kMeetingsPath, call);
}

portus::Reply MeetingFixture::send_from_glab(const std::string& user_id, MeetingCall call) {
	return send(signed_by_glab(std::move(call), kMeetingsPath, user_id, booking_statement().at("groups"),
		login.authorization(user_id)));
}

portus::Reply MeetingBrowser::send(MeetingCall call) {
	std::string sent;
	for (const auto& [name, value] : cookies) sent.append(sent.empty() ? "" : "; ").append(name).append("=").append(value);
	if (!sent.empty()) call.headers.emplace_back("cookie", sent);
	portus::Reply reply = service_.send(call);
	keep(reply);
	return reply;
}

void MeetingBrowser::log_in(const std::string& user_id) {
	const portus::Json started = json_of(send("POST", "/session/login/start", portus::Json::object()));
	const portus::Reply completed = send("POST", "/session/login/complete", portus::Json::object(
		{{"nonce", started.at("nonce")}, {"code", user_id}, {"verifier", std::string(43, 'v')}}));
	CHECK(completed.status == 200);
}

std::string MeetingBrowser::create_meeting(const portus::Json& body) {
	const portus::Reply reply = send("POST", "", body);
	CHECK(reply.status == 201);
	return json_of(reply).at("id").as_string();
}

void MeetingBrowser::keep(const portus::Reply& reply) {
	for (const std::string& header : header_values(reply, "Set-Cookie")) {
		const std::string pair = header.substr(0, header.find(';'));
		const std::string name = pair.substr(0, pair.find('='));
		if (header.contains("Max-Age=0")) {
			cookies.erase(name);
		} else {
			cookies[name] = pair.substr(name.size() + 1);
		}
	}
}

}
