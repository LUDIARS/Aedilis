#include "meet/space_store.hpp"

#include <utility>

namespace aedilis::meet {

namespace {

using persistence::SqlValues;

constexpr const char* kGlabEventSource = "glab-event";

// The statements for one of the two tables. Where a space is looked for, the key comes last.
struct SpaceTable {
	const char* find;
	const char* insert;
	const char* store_made;
	const char* store_status;
};

constexpr SpaceTable kMeetingTable = {
	"SELECT organizer_id,creator_id,space_name,meeting_uri,status FROM meeting_meet WHERE meeting_id=?",
	"INSERT INTO meeting_meet(organizer_id,creator_id,status,updated_at,meeting_id) VALUES(?,?,?,?,?)",
	"UPDATE meeting_meet SET space_name=?,meeting_uri=?,status=?,updated_at=? WHERE meeting_id=?",
	"UPDATE meeting_meet SET status=?,updated_at=? WHERE meeting_id=?",
};

constexpr SpaceTable kEventTable = {
	"SELECT organizer_id,creator_id,space_name,meeting_uri,status FROM meet_external_space "
	"WHERE source=? AND resource_id=?",
	"INSERT INTO meet_external_space(organizer_id,creator_id,status,updated_at,source,resource_id) "
	"VALUES(?,?,?,?,?,?)",
	"UPDATE meet_external_space SET space_name=?,meeting_uri=?,status=?,updated_at=? "
	"WHERE source=? AND resource_id=?",
	"UPDATE meet_external_space SET status=?,updated_at=? WHERE source=? AND resource_id=?",
};

const SpaceTable& table_of(const SpaceOwner& owner) {
	return owner.kind == SpaceKind::Meeting ? kMeetingTable : kEventTable;
}

// values, followed by the key of the owner's row.
SqlValues with_key(SqlValues values, const SpaceOwner& owner) {
	if (owner.kind == SpaceKind::GlabEvent) values.emplace_back(kGlabEventSource);
	values.emplace_back(owner.id);
	return values;
}

}

std::optional<StoredSpace> find_space(persistence::SqlSession& session, const SpaceOwner& owner) {
	const std::optional<persistence::Row> row = session.get(table_of(owner).find, with_key({}, owner));
	if (!row) return std::nullopt;
	return StoredSpace{
		.organizer_id = row->text("organizer_id"),
		.creator_id = row->text("creator_id"),
		.name = row->optional_text("space_name"),
		.uri = row->optional_text("meeting_uri"),
		.status = row->text("status"),
	};
}

void insert_space(persistence::SqlSession& session, const SpaceOwner& owner, const std::string& organizer_id,
	const std::string& creator_id, std::int64_t now_ms) {
	session.run(table_of(owner).insert, with_key({organizer_id, creator_id, kSpaceCreating, now_ms}, owner));
}

void store_made_space(persistence::SqlSession& session, const SpaceOwner& owner, const GoogleSpace& made,
	std::int64_t now_ms) {
	session.run(table_of(owner).store_made, with_key({made.name, made.uri, kSpaceConfiguring, now_ms}, owner));
}

void store_space_status(persistence::SqlSession& session, const SpaceOwner& owner, std::string_view status,
	std::int64_t now_ms) {
	session.run(table_of(owner).store_status, with_key({status, now_ms}, owner));
}

bool is_google_account_in_use(persistence::SqlSession& session, const std::string& user_id) {
	return session.get("SELECT meeting_id FROM meeting_meet WHERE creator_id=? OR organizer_id=? LIMIT 1",
		{user_id, user_id}).has_value();
}

portus::Json space_json(const std::optional<StoredSpace>& space) {
	if (!space) return portus::Json::object({{"status", "none"}});
	if (space->is_ready() && space->uri && !space->uri->empty()) {
		return portus::Json::object({{"status", space->status}, {"url", *space->uri}});
	}
	return portus::Json::object({{"status", space->status}});
}

}
