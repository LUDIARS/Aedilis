#include "support/meeting_fixture.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "booking_access/booking_context.hpp"
#include "facility/local_facility_source.hpp"
#include "meetings/meeting_routes.hpp"
#include "portus/util.hpp"
#include "support/booking_assertion.hpp"
#include "support/test.hpp"

namespace aedilis::testing {

namespace {

constexpr std::string_view kMeetingsPath = "/api/meetings";

bool is_reading(const MeetingCall& call) {
	return call.method == "GET" || call.method == "HEAD";
}

bool names(const MeetingCall& call, std::string_view header) {
	return std::ranges::any_of(call.headers,
		[header](const auto& item) { return portus::to_lower(item.first) == header; });
}

portus::RequestContext request_of(const MeetingCall& call) {
	portus::RequestContext ctx;
	ctx.method = call.method;
	ctx.target = std::string(kMeetingsPath) + call.path;
	ctx.path = ctx.target.substr(0, ctx.target.find('?'));
	ctx.remote_addr = "127.0.0.1";
	if (!is_reading(call)) {
		ctx.body = call.body;
		if (!names(call, "origin")) ctx.headers.add("origin", kMeetingOrigin);
		if (!names(call, "content-type")) ctx.headers.add("content-type", "application/json");
	}
	for (const auto& [name, value] : call.headers) ctx.headers.add(name, value);
	return ctx;
}

portus::RouterOptions strict_routes() {
	portus::RouterOptions options;
	options.strict_paths = true;
	options.head_uses_get = true;
	return options;
}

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
	portus::RequestContext ctx = request_of(call);
	const portus::Router router(meetings::meeting_routes(services), strict_routes());
	const std::optional<portus::RouteMatch> match = router.match(ctx.method, ctx.target);
	if (!match) {
		report_failure(__FILE__, __LINE__, "no route for " + ctx.method + " " + ctx.target);
		return portus::Reply(404);
	}
	ctx.params = match->params;
	return match->def->handler(ctx);
}

portus::Reply MeetingFixture::send_from_glab(const std::string& user_id, MeetingCall call) {
	constexpr std::int64_t kLifetimeMs = 20'000;
	portus::Json statement = booking_statement();
	statement.set("userId", user_id);
	statement.set("method", call.method);
	statement.set("path", std::string(kMeetingsPath) + call.path);
	statement.set("bodyHash", portus::hex(portus::sha256(is_reading(call) ? std::string() : call.body)));
	statement.set("expiresAt", portus::now_ms() + kLifetimeMs);
	call.headers.emplace_back("authorization", login.authorization(user_id));
	call.headers.emplace_back(booking_access::kBookingContextHeader, sign_booking_statement(statement));
	return send(call);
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

std::vector<std::string> header_values(const portus::Reply& reply, std::string_view name) {
	std::vector<std::string> values;
	for (const auto& [key, value] : reply.headers) {
		if (key == name) values.push_back(value);
	}
	return values;
}

std::string set_cookie(const portus::Reply& reply, std::string_view cookie) {
	for (const std::string& header : header_values(reply, "Set-Cookie")) {
		if (header.starts_with(std::string(cookie) + "=")) return header;
	}
	return "";
}

portus::Json json_of(const portus::Reply& reply) {
	return portus::Json::parse(reply.body);
}

std::string error_of(const portus::Reply& reply) {
	return json_of(reply).at("error").as_string();
}

}
