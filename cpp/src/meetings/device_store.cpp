#include "meetings/device_store.hpp"

#include "meetings/device_credential.hpp"
#include "meetings/identity_store.hpp"

namespace aedilis::meetings {

namespace {

// The only meeting a Discord participant may act in, or nullopt for every other identity.
std::optional<std::string> discord_meeting_of(persistence::SqlSession& session, const std::string& owner_id) {
	const std::optional<persistence::Row> row =
		session.get("SELECT meeting_id FROM meeting_discord_respondent WHERE owner_id=?", {owner_id});
	if (!row) return std::nullopt;
	return row->text("meeting_id");
}

}

std::optional<MeetingIdentity> find_device_identity(persistence::SqlSession& session,
	const std::optional<std::string>& cookie_value, const std::optional<std::string>& discord_meeting_id,
	std::int64_t now_ms) {
	const std::optional<DeviceCredential> credential =
		cookie_value ? parse_device_credential(*cookie_value) : std::nullopt;
	if (!credential) return std::nullopt;
	const std::optional<persistence::Row> row = session.get(
		"SELECT owner_id,salt,digest FROM meeting_device WHERE id=? AND expires_at>?", {credential->id, now_ms});
	if (!row || !matches({row->text("salt"), row->text("digest")}, credential->secret)) return std::nullopt;
	const std::string& owner_id = row->text("owner_id");
	if (discord_meeting_of(session, owner_id) != discord_meeting_id) return std::nullopt;
	return find_identity(session, owner_id);
}

std::string add_device(persistence::SqlSession& session, std::string_view owner_id, std::chrono::seconds lifetime,
	std::int64_t now_ms) {
	const DeviceCredential credential = new_device_credential();
	const SecretHash hash = hash_secret(credential.secret);
	const std::int64_t expires_at = now_ms + std::chrono::milliseconds(lifetime).count();
	session.run("DELETE FROM meeting_device WHERE expires_at<=?", {now_ms});
	session.run("INSERT INTO meeting_device(id,owner_id,salt,digest,expires_at) VALUES(?,?,?,?,?)",
		{credential.id, owner_id, hash.salt, hash.digest, expires_at});
	return credential.cookie_value();
}

void remove_device(persistence::SqlSession& session, std::string_view cookie_value) {
	const std::optional<DeviceCredential> credential = parse_device_credential(cookie_value);
	if (credential) session.run("DELETE FROM meeting_device WHERE id=?", {credential->id});
}

void remove_devices_of(persistence::SqlSession& session, std::string_view owner_id) {
	session.run("DELETE FROM meeting_device WHERE owner_id = ?", {owner_id});
}

}
