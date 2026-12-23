#include "meetings/concordia_handoff.hpp"

#include <cstddef>

#include "cernere/composite_metadata.hpp"
#include "http/external_json.hpp"
#include "meetings/body_fields.hpp"
#include "meetings/discord_id.hpp"
#include "meetings/meeting_refusal.hpp"
#include "portus/text.hpp"

namespace aedilis::meetings {

namespace {

constexpr int kTimeoutMs = 8000;
constexpr std::size_t kMaxResponseBytes = 16 * 1024;
constexpr http::JsonLimits kProofLimits{.max_bytes = 3 * kMaxResponseBytes, .max_values = 256, .max_depth = 8};
constexpr std::size_t kMaxDisplayNameLength = 80;

portus::FetchResponse send_code(const http::HttpCall& ask_concordia, const DiscordHandoffConfig& config,
	const DiscordHandoff& handoff) {
	portus::FetchRequest request;
	request.method = "POST";
	request.headers = {{"content-type", "application/json"}};
	request.body = portus::Json::object({
		{"code", handoff.code},
		{"meetingId", handoff.meeting_id},
		{"audience", handoff.audience},
	}).dump();
	request.timeout_ms = kTimeoutMs;
	request.max_response_bytes = kMaxResponseBytes;
	try {
		return ask_concordia(config.concordia_origin + "/v1/discord/meeting-handoffs/consume", request);
	} catch (const portus::FetchError&) {
		throw MeetingRefusal(503, "本人確認を完了できませんでした。Discordで新しいリンクを取得してください");
	}
}

}

bool is_handoff_code(std::string_view text) noexcept {
	// The same form as the capabilities of Cernere: 32 bytes in base64url.
	return cernere::is_capability(text);
}

DiscordMember read_discord_proof(const portus::Json& proof, const DiscordHandoff& handoff,
	std::string_view guild_id) {
	const std::string& user_id = proof.at("discordUserId").as_string();
	const std::string& display_name = proof.at("displayName").as_string();
	const bool is_valid = proof.at("meetingId").as_string() == handoff.meeting_id
		&& proof.at("audience").as_string() == handoff.audience && proof.at("guildId").as_string() == guild_id
		&& is_discord_id(user_id) && !portus::ecma_trim(display_name).empty()
		&& portus::utf16_length(display_name) <= kMaxDisplayNameLength;
	if (!is_valid) throw MeetingRefusal(403, "Discordの本人確認結果を検証できませんでした");
	return {user_id, std::string(guild_id), display_name};
}

DiscordMember consume_discord_handoff(const http::HttpCall& ask_concordia, const DiscordHandoffConfig& config,
	const DiscordHandoff& handoff) {
	const portus::FetchResponse response = send_code(ask_concordia, config, handoff);
	if (!response.ok()) {
		throw MeetingRefusal(403,
			"リンクが期限切れ・使用済み、または組織への所属を確認できません。Discordで取得し直してください");
	}
	const portus::Json proof = http::parse_external_json(portus::utf8_decode_lossy(response.body), kProofLimits);
	return read_discord_proof(require_object(proof), handoff, config.guild_id);
}

}
