#include "meetings/discord_identity.hpp"

#include "meetings/discord_id.hpp"
#include "meetings/meeting_refusal.hpp"

namespace aedilis::meetings {

namespace {

portus::Json ask_for_claims(const cernere::ProjectRequest& ask_cernere, const std::string& user_id) {
	try {
		return ask_cernere("managed_project", "get_identity_claims", portus::Json::object({
			{"userId", user_id},
			{"claims", portus::Json::array({"discord_id"})},
		}));
	} catch (const cernere::ProjectRequestError&) {
		throw MeetingRefusal(503, "CernereのDiscord連携権限を確認できません");
	}
}

}

std::string linked_discord_id(const cernere::ProjectRequest& ask_cernere, const std::string& user_id) {
	constexpr std::size_t kMinLength = 10;
	constexpr std::size_t kMaxLength = 25;
	const portus::Json claims = ask_for_claims(ask_cernere, user_id);
	const std::string& id = claims.at("discord_id").as_string();
	if (!is_discord_id(id, kMinLength, kMaxLength)) {
		throw MeetingRefusal(409, "CernereでDiscordアカウントを連携してください");
	}
	return id;
}

}
