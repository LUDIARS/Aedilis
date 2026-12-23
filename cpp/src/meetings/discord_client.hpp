#pragma once
// Sending a direct message as the Discord bot (sendDiscord in discord.ts; meetings-session.md §4.4).
#include <cstdint>
#include <stdexcept>
#include <string>

#include "http/http_call.hpp"
#include "portus/net.hpp"

namespace aedilis::meetings {

// Discord answered with a status other than 2xx. what() is "discord_http_<status>".
class DiscordDeliveryError : public std::runtime_error {
public:
	DiscordDeliveryError(int status, std::int64_t retry_after_ms)
		: std::runtime_error("discord_http_" + std::to_string(status)), status_(status),
		  retry_after_ms_(retry_after_ms) {}

	[[nodiscard]] int status() const noexcept { return status_; }
	// How long Discord wants to be left alone: 1 s to 1 h.
	[[nodiscard]] std::int64_t retry_after_ms() const noexcept { return retry_after_ms_; }

private:
	int status_;
	std::int64_t retry_after_ms_;
};

struct DiscordMessage {
	std::string recipient_id;	// the Discord account
	std::string delivery_id;	// the same for every attempt, so that Discord drops a quick repetition
	std::string content;		// mentions in it have no effect
};

class DiscordClient {
public:
	// bot_token is a secret: it only goes into the Authorization header. cancel breaks off a running request.
	DiscordClient(std::string bot_token, http::HttpCall call, portus::FetchCancelFlag cancel);

	// Open the channel with the recipient and send the message. Returns the message's ID. Blocks for at most 30 s.
	// Throws DiscordDeliveryError, portus::FetchError, portus::JsonError, and std::runtime_error for an answer of
	// another form.
	[[nodiscard]] std::string send(const DiscordMessage& message) const;

private:
	// POST to a path of the API. Returns the ID of what it created.
	[[nodiscard]] std::string create(const std::string& path, const portus::Json& body) const;

	const std::string bot_token_;
	const http::HttpCall call_;
	const portus::FetchCancelFlag cancel_;
};

}
