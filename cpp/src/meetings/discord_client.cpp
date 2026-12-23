#include "meetings/discord_client.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>

#include "http/external_json.hpp"
#include "meetings/discord_id.hpp"
#include "portus/crypto.hpp"
#include "portus/text.hpp"

namespace aedilis::meetings {

namespace {

constexpr const char* kApiUrl = "https://discord.com/api/v10";
constexpr int kTimeoutMs = 15000;
constexpr std::size_t kMaxResponseBytes = 256 * 1024;
constexpr http::JsonLimits kAnswerLimits{.max_bytes = 3 * kMaxResponseBytes, .max_values = 8192, .max_depth = 32};
constexpr int kTooManyRequests = 429;
constexpr double kDefaultRetrySeconds = 60;
constexpr double kMinRetryMs = 1000;
constexpr double kMaxRetryMs = 3'600'000;
constexpr std::size_t kNonceLength = 24;

portus::Json parse_answer(const portus::FetchResponse& response) {
	return http::parse_external_json(portus::utf8_decode_lossy(response.body), kAnswerLimits);
}

// Number(retry_after || 60) seconds. Node fails on a text that is not a number; here it counts as missing.
std::int64_t retry_delay(const portus::Json& answer) {
	const portus::Json& retry_after = answer.at("retry_after");
	const double given = retry_after.is_string() ? portus::js_number(retry_after.as_string()).value_or(0)
		: retry_after.as_number();
	const double seconds = given == 0 ? kDefaultRetrySeconds : given;
	return static_cast<std::int64_t>(std::clamp(seconds * 1000, kMinRetryMs, kMaxRetryMs));
}

DiscordDeliveryError delivery_error(const portus::FetchResponse& response) {
	const bool names_delay = response.status == kTooManyRequests;
	return {response.status, retry_delay(names_delay ? parse_answer(response) : portus::Json())};
}

}

DiscordClient::DiscordClient(std::string bot_token, http::HttpCall call, portus::FetchCancelFlag cancel)
	: bot_token_(std::move(bot_token)), call_(std::move(call)), cancel_(std::move(cancel)) {}

std::string DiscordClient::send(const DiscordMessage& message) const {
	const std::string channel_id =
		create("/users/@me/channels", portus::Json::object({{"recipient_id", message.recipient_id}}));
	// It becomes part of the next address.
	if (!is_discord_id(channel_id, 1, channel_id.size())) throw std::runtime_error("discord_invalid_response");
	return create("/channels/" + channel_id + "/messages", portus::Json::object({
		{"content", message.content},
		{"allowed_mentions", portus::Json::object({{"parse", portus::Json::array()}})},
		{"nonce", portus::hex(portus::sha256(message.delivery_id)).substr(0, kNonceLength)},
		{"enforce_nonce", true},
	}));
}

std::string DiscordClient::create(const std::string& path, const portus::Json& body) const {
	portus::FetchRequest request;
	request.method = "POST";
	request.headers = {{"authorization", "Bot " + bot_token_}, {"content-type", "application/json"}};
	request.body = body.dump();
	request.timeout_ms = kTimeoutMs;
	request.max_response_bytes = kMaxResponseBytes;
	request.cancel = cancel_;
	const portus::FetchResponse response = call_(kApiUrl + path, request);
	if (!response.ok()) throw delivery_error(response);
	const portus::Json answer = parse_answer(response);
	const portus::Json& id = answer.at("id");
	if (!id.is_string()) throw std::runtime_error("discord_invalid_response");
	return id.as_string();
}

}
