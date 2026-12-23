#include "meet/organizer_store.hpp"

#include "booking_access/audience_store.hpp"
#include "booking_access/booking_group.hpp"

namespace aedilis::meet {

namespace {

std::optional<std::string> user_id_of(const std::optional<persistence::Row>& row) {
	if (!row) return std::nullopt;
	return row->text("user_id");
}

}

std::optional<std::string> find_main_organizer(persistence::SqlSession& session) {
	return user_id_of(session.get("SELECT user_id FROM meet_organizer WHERE singleton=1"));
}

std::optional<std::string> find_organization_organizer(persistence::SqlSession& session,
	const std::string& organization_id) {
	return user_id_of(session.get(
		"SELECT user_id FROM meet_group_organizer WHERE group_kind='organization' AND group_id=?", {organization_id}));
}

bool is_any_organizer(persistence::SqlSession& session, const std::string& user_id) {
	return find_main_organizer(session) == user_id
		|| session.get("SELECT user_id FROM meet_group_organizer WHERE user_id=? LIMIT 1", {user_id}).has_value();
}

void save_main_organizer(persistence::SqlSession& session, const std::string& user_id) {
	session.run("INSERT INTO meet_organizer(singleton,user_id) VALUES(1,?) "
		"ON CONFLICT(singleton) DO UPDATE SET user_id=excluded.user_id", {user_id});
}

void save_organization_organizer(persistence::SqlSession& session, const std::string& organization_id,
	const std::string& user_id, std::int64_t now_ms) {
	session.run("INSERT INTO meet_group_organizer(group_kind,group_id,user_id,updated_at) VALUES('organization',?,?,?) "
		"ON CONFLICT(group_kind,group_id) DO UPDATE SET user_id=excluded.user_id,updated_at=excluded.updated_at",
		{organization_id, user_id, now_ms});
}

std::optional<std::string> choose_organizer(persistence::SqlSession& session,
	const std::optional<std::string>& organization_id) {
	if (organization_id) {
		std::optional<std::string> own = find_organization_organizer(session, *organization_id);
		if (own) return own;
	}
	return find_main_organizer(session);
}

std::optional<std::string> choose_meeting_organizer(persistence::SqlSession& session, const std::string& meeting_id) {
	const std::optional<booking_access::BookingGroup> group =
		booking_access::read_audience(session, booking_access::BookingResource::Meeting, meeting_id).group;
	const bool is_for_organization = group && group->kind == booking_access::GroupKind::Organization;
	return choose_organizer(session, is_for_organization ? std::optional(group->id) : std::nullopt);
}

}
