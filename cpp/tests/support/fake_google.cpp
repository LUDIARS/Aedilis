#include "support/fake_google.hpp"

#include <algorithm>
#include <utility>

#include "support/test.hpp"

namespace aedilis::testing {

http::HttpCall FakeGoogle::function() {
	return [this](const std::string& url, const portus::FetchRequest& request) {
		const GoogleCall call{request.method + " " + url, request};
		calls.push_back(call);
		if (before_answer) before_answer(call);
		return fetch_answer(200, answer(call).dump());
	};
}

int FakeGoogle::count(std::string_view name) const {
	return static_cast<int>(std::ranges::count(calls, name, &GoogleCall::name));
}

std::string FakeGoogle::steps() const {
	std::string out;
	for (const GoogleCall& call : calls) {
		const std::string path = call.name.substr(0, call.name.find('?'));
		if (!out.empty()) out += " ";
		out += call.request.method + ":" + path.substr(path.rfind('/') + 1);
	}
	return out;
}

portus::Json FakeGoogle::answer(const GoogleCall& call) {
	using portus::Json;
	if (call.name == "POST https://oauth2.googleapis.com/token") return token_answer;
	if (call.name == "GET https://openidconnect.googleapis.com/v1/userinfo") return account;
	if (call.name == "POST https://meet.googleapis.com/v2/spaces") {
		++made_spaces_;
		return Json::object({
			{"name", "spaces/space-" + std::to_string(made_spaces_)},
			{"meetingUri", "https://meet.google.com/abc-" + std::string(static_cast<std::size_t>(made_spaces_), 'x')},
		});
	}
	if (!call.name.contains("https://meet.googleapis.com/v2/spaces/space-")) {
		report_failure(__FILE__, __LINE__, "unexpected call " + call.name);
	}
	if (call.request.method == "GET") return Json::object({{"members", Json(members)}});
	if (call.request.method == "POST") {
		Json member = Json::parse(call.request.body);
		const std::string space = call.name.substr(call.name.find("spaces/"));
		member.set("name", space + "/member-" + std::to_string(members.size() + 1));
		members.push_back(member);
		return member;
	}
	return Json::object();
}

portus::FetchResponse fetch_answer(int status, std::string body) {
	portus::FetchResponse response;
	response.status = status;
	response.body = std::move(body);
	return response;
}

}
