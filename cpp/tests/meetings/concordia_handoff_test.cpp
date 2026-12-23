// Asking Concordia who came over from Discord (meetings-session.md §4.3, §7.12, §9.10).
#include "meetings/concordia_handoff.hpp"

#include <string>
#include <utility>

#include "support/refusal.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::meetings;
using aedilis::testing::refusal_of;
using portus::Json;

constexpr const char* kGuild = "123456789012345678";
const DiscordHandoff kHandoff{.code = std::string(43, 'c'), .meeting_id = "one", .audience = "https://ae.example"};
const DiscordHandoffConfig kConfig{.concordia_origin = "http://127.0.0.1:1234", .guild_id = kGuild};

Json proof() {
	return Json::object({{"meetingId", "one"}, {"audience", "https://ae.example"}, {"guildId", kGuild},
		{"discordUserId", "987654321098765432"}, {"displayName", " Member "}});
}

aedilis::http::HttpCall answering(int status, std::string body) {
	return [status, body = std::move(body)](const std::string&, const portus::FetchRequest&) {
		portus::FetchResponse response;
		response.status = status;
		response.body = body;
		return response;
	};
}

std::string refusal(const aedilis::http::HttpCall& call) {
	return refusal_of([&call] { return consume_discord_handoff(call, kConfig, kHandoff); });
}

}

AEDILIS_TEST(handoff_codes_have_43_characters) {
	CHECK(is_handoff_code(std::string(43, '_')));
	CHECK(!is_handoff_code(std::string(42, 'a')));
	CHECK(!is_handoff_code(std::string(42, 'a') + "="));
}

AEDILIS_TEST(a_code_is_sent_to_concordia_once) {
	int calls = 0;
	const DiscordMember member = consume_discord_handoff(
		[&calls](const std::string& url, const portus::FetchRequest& request) {
			++calls;
			CHECK(url == "http://127.0.0.1:1234/v1/discord/meeting-handoffs/consume");
			CHECK(request.method == "POST");
			CHECK(request.body == Json::object({{"code", std::string(43, 'c')}, {"meetingId", "one"},
				{"audience", "https://ae.example"}}).dump());
			portus::FetchResponse response;
			response.status = 200;
			response.body = proof().dump();
			return response;
		}, kConfig, kHandoff);
	CHECK(calls == 1);
	CHECK(member.user_id == "987654321098765432");
	CHECK(member.guild_id == kGuild);
	CHECK(member.display_name == " Member ");	// as Concordia gave it
}

AEDILIS_TEST(a_proof_is_for_this_meeting_service_and_server) {
	constexpr const char* kRefusal = "403 Discordの本人確認結果を検証できませんでした";
	for (const auto& [key, value] : {std::pair("meetingId", Json("another")), std::pair("audience", Json("https://x")),
			 std::pair("guildId", Json("1")), std::pair("discordUserId", Json("42")), std::pair("displayName", Json(" ")),
			 std::pair("displayName", Json(std::string(81, 'x'))), std::pair("discordUserId", Json())}) {
		Json changed = proof();
		changed.set(key, value);
		CHECK(refusal_of([&changed] { return read_discord_proof(changed, kHandoff, kGuild); }) == kRefusal);
	}
}

AEDILIS_TEST(failures_of_concordia_are_explained) {
	CHECK(refusal([](const std::string&, const portus::FetchRequest&) -> portus::FetchResponse {
		throw portus::FetchError("refused");
	}) == "503 本人確認を完了できませんでした。Discordで新しいリンクを取得してください");
	CHECK(refusal(answering(404, "{}"))
		== "403 リンクが期限切れ・使用済み、または組織への所属を確認できません。Discordで取得し直してください");
	CHECK(refusal(answering(200, "[]")) == "400 入力形式が不正です");
}
