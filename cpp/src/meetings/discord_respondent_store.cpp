#include "meetings/discord_respondent_store.hpp"

#include "meetings/identity_store.hpp"

namespace aedilis::meetings {

std::optional<std::string> find_discord_name(persistence::SqlSession& session, std::string_view meeting_id,
	std::string_view owner_id) {
	const std::optional<persistence::Row> row = session.get(
		"SELECT display_name FROM meeting_discord_respondent WHERE meeting_id=? AND owner_id=?",
		{meeting_id, owner_id});
	if (!row) return std::nullopt;
	return row->text("display_name");
}

std::string ensure_discord_respondent(persistence::SqlSession& session, std::string_view meeting_id,
	const DiscordMember& member, std::int64_t now_ms) {
	const std::optional<persistence::Row> known = session.get(
		"SELECT owner_id FROM meeting_discord_respondent WHERE meeting_id=? AND guild_id=? AND discord_user_id=?",
		{meeting_id, member.guild_id, member.user_id});
	if (known) {
		const std::string& owner_id = known->text("owner_id");
		session.run("UPDATE meeting_discord_respondent SET display_name=? WHERE owner_id=?",
			{member.display_name, owner_id});
		return owner_id;
	}
	const MeetingIdentity identity = insert_identity(session, std::nullopt, now_ms);
	session.run("INSERT INTO meeting_discord_respondent(meeting_id,discord_user_id,guild_id,display_name,owner_id) "
		"VALUES(?,?,?,?,?)",
		{meeting_id, member.user_id, member.guild_id, member.display_name, identity.id});
	return identity.id;
}

}
