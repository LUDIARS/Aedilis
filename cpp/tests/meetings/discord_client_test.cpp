// Sending a direct message (sendDiscord; meetings-session.md §4.4, §9.10).
#include "meetings/discord_client.hpp"

#include <atomic>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "portus/crypto.hpp"
#include "portus/util.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::meetings;

const DiscordMessage kMessage{.recipient_id = "987654321098765432", .delivery_id = "notice", .content = "text"};

portus::FetchResponse answer(int status, std::string body) {
	portus::FetchResponse response;
	response.status = status;
	response.body = std::move(body);
	return response;
}

DiscordClient client_of(aedilis::http::HttpCall call) {
	return {"bot-token", std::move(call), std::make_shared<std::atomic<bool>>(false)};
}

// What becomes of Discord's answer to the first request.
std::optional<DiscordDeliveryError> refusal_to(int status, const std::string& body) {
	const DiscordClient client =
		client_of([&](const std::string&, const portus::FetchRequest&) { return answer(status, body); });
	try {
		static_cast<void>(client.send(kMessage));
	} catch (const DiscordDeliveryError& error) {
		return error;
	}
	return std::nullopt;
}

}

AEDILIS_TEST(a_message_goes_through_a_channel_with_the_recipient) {
	std::vector<std::string> sent;
	const DiscordClient client = client_of([&sent](const std::string& url, const portus::FetchRequest& request) {
		CHECK(request.method == "POST");
		CHECK(request.headers.front() == portus::HeaderList::value_type("authorization", "Bot bot-token"));
		sent.push_back(url + " " + request.body);
		return answer(200, sent.size() == 1 ? R"({"id":"1234"})" : R"({"id":"5678"})");
	});
	CHECK(client.send(kMessage) == "5678");
	CHECK(sent.size() == 2);
	CHECK(sent.front() == R"(https://discord.com/api/v10/users/@me/channels {"recipient_id":"987654321098765432"})");
	const std::string nonce = portus::hex(portus::sha256("notice")).substr(0, 24);
	CHECK(sent.back() == R"(https://discord.com/api/v10/channels/1234/messages {"content":"text",)"
		R"("allowed_mentions":{"parse":[]},"nonce":")" + nonce + R"(","enforce_nonce":true})");
}

AEDILIS_TEST(a_channel_id_must_fit_into_an_address) {
	for (const char* const body : {R"({"id":"12/34"})", R"({"id":""})", R"({"id":1234})", "{}"}) {
		const DiscordClient client =
			client_of([body](const std::string&, const portus::FetchRequest&) { return answer(200, body); });
		CHECK_THROWS_MESSAGE(client.send(kMessage), std::runtime_error, "discord_invalid_response");
	}
}

AEDILIS_TEST(discord_says_how_long_to_wait) {
	const auto waits = [](const std::string& body) {
		const std::optional<DiscordDeliveryError> error = refusal_to(429, body);
		return error ? error->retry_after_ms() : 0;
	};
	CHECK(waits(R"({"retry_after":2.5})") == 2500);
	CHECK(waits(R"({"retry_after":"5"})") == 5000);
	CHECK(waits(R"({"retry_after":0.1})") == 1000);
	CHECK(waits(R"({"retry_after":99999})") == 3'600'000);
	CHECK(waits(R"({"retry_after":"soon"})") == 60'000);
	CHECK(waits("{}") == 60'000);
}

AEDILIS_TEST(other_refusals_name_their_status_only) {
	const std::optional<DiscordDeliveryError> error = refusal_to(403, "private detail");
	CHECK(error.has_value());
	CHECK(error && error->status() == 403);
	CHECK(error && std::string(error->what()) == "discord_http_403");
}
