// Matching answers to requests on the project connection (auth.md §4.3, §9.3). No connection is opened.
#include "cernere/project_requests.hpp"

#include <chrono>
#include <functional>
#include <future>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "support/test.hpp"

namespace {

using aedilis::cernere::ProjectRequestError;
using aedilis::cernere::ProjectRequests;
using portus::Json;

constexpr std::chrono::milliseconds kLong{5000};
constexpr std::chrono::milliseconds kShort{50};

// Lets the answer to each request be given while it is being sent.
class AnsweringRequests {
public:
	// answer gets the sent message and returns the messages that come back.
	explicit AnsweringRequests(std::function<std::vector<Json>(const Json& sent)> answer) {
		requests.open([this, answer = std::move(answer)](std::string_view text) {
			sent = Json::parse(text);
			for (const Json& message : answer(sent)) requests.receive(message.dump());
		});
	}

	ProjectRequests requests;
	Json sent;
};

Json answer_to(const Json& sent, std::string_view type) {
	return Json::object({{"type", type}, {"request_id", sent.at("request_id")}});
}

}

AEDILIS_TEST(project_request_returns_the_payload_of_its_answer) {
	AnsweringRequests connection([](const Json& sent) {
		Json other = answer_to(sent, "module_response");
		other.set("request_id", "aedilis-0-0");
		other.set("payload", "other");
		Json own = answer_to(sent, "module_response");
		own.set("payload", Json::object({{"grade", 3}}));
		return std::vector<Json>({other, own});
	});
	const Json payload = connection.requests.request("managed_project", "get_user_data",
		Json::object({{"userId", "user-42"}}), kLong);
	CHECK(payload.dump() == R"({"grade":3})");
	CHECK(connection.sent.at("type").as_string() == "module_request");
	CHECK(connection.sent.at("request_id").as_string().starts_with("aedilis-"));
	CHECK(connection.sent.at("module").as_string() == "managed_project");
	CHECK(connection.sent.at("action").as_string() == "get_user_data");
	CHECK(connection.sent.at("payload").dump() == R"({"userId":"user-42"})");
}

AEDILIS_TEST(project_answer_without_a_payload_is_an_empty_object) {
	AnsweringRequests connection(
		[](const Json& sent) { return std::vector<Json>({answer_to(sent, "module_response")}); });
	CHECK(connection.requests.request("m", "a", Json::object(), kLong).dump() == "{}");
}

AEDILIS_TEST(project_error_answers_are_exceptions) {
	AnsweringRequests refused([](const Json& sent) {
		Json error = answer_to(sent, "error");
		error.set("message", "project not authorized for cross-project read");
		return std::vector<Json>({error});
	});
	CHECK_THROWS_MESSAGE(refused.requests.request("m", "a", Json::object(), kLong), ProjectRequestError,
		"project not authorized for cross-project read");
	AnsweringRequests unexplained([](const Json& sent) { return std::vector<Json>({answer_to(sent, "error")}); });
	CHECK_THROWS_MESSAGE(unexplained.requests.request("m", "a", Json::object(), kLong), ProjectRequestError,
		"cernere module_request failed");
	AnsweringRequests unknown([](const Json& sent) { return std::vector<Json>({answer_to(sent, "state")}); });
	CHECK_THROWS_MESSAGE(unknown.requests.request("m", "a", Json::object(), kLong), ProjectRequestError,
		"unexpected cernere WS response type: state");
}

AEDILIS_TEST(project_request_without_an_answer_times_out) {
	AnsweringRequests silent([](const Json&) { return std::vector<Json>(); });
	CHECK_THROWS_MESSAGE(silent.requests.request("m", "a", Json::object(), kShort), ProjectRequestError,
		"cernere module_request timed out: m.a");
	// The late answer belongs to nobody.
	silent.requests.receive(answer_to(silent.sent, "module_response").dump());
}

AEDILIS_TEST(project_request_without_a_connection_fails_at_once) {
	ProjectRequests requests;
	CHECK_THROWS_MESSAGE(requests.request("m", "a", Json::object(), kLong), ProjectRequestError,
		"cernere project WS is not connected");
}

AEDILIS_TEST(closing_fails_the_waiting_project_requests) {
	ProjectRequests requests;
	std::promise<void> sent;
	requests.open([&sent](std::string_view) { sent.set_value(); });
	std::future<Json> waiting =
		std::async(std::launch::async, [&requests] { return requests.request("m", "a", Json::object(), kLong); });
	sent.get_future().wait();
	requests.close("cernere project WS disconnected");
	CHECK_THROWS_MESSAGE(waiting.get(), ProjectRequestError, "cernere project WS disconnected");
	CHECK_THROWS_MESSAGE(requests.request("m", "a", Json::object(), kLong), ProjectRequestError,
		"cernere project WS is not connected");
}

AEDILIS_TEST(project_ping_is_answered) {
	ProjectRequests requests;
	std::vector<std::string> sent;
	requests.open([&sent](std::string_view text) { sent.emplace_back(text); });
	requests.receive(R"({"type":"ping","ts":123456})");
	requests.receive(R"({"type":"ping"})");
	CHECK(sent == std::vector<std::string>({R"({"type":"pong","ts":123456})", R"({"type":"pong"})"}));
}

AEDILIS_TEST(unreadable_project_messages_are_ignored) {
	ProjectRequests requests;
	std::vector<std::string> sent;
	requests.open([&sent](std::string_view text) { sent.emplace_back(text); });
	for (const std::string_view text : {"", "{", "null", "[]", "\"ping\"", R"({"type":"module_response"})",
			 R"({"type":"module_response","request_id":5})"}) {
		requests.receive(text);
	}
	CHECK(sent.empty());
}
