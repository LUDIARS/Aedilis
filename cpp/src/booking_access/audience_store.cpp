#include "booking_access/audience_store.hpp"

#include <stdexcept>
#include <string_view>
#include <utility>

namespace aedilis::booking_access {

namespace {

std::string_view resource_text(BookingResource type) noexcept {
	return type == BookingResource::Reservation ? "reservation" : "meeting";
}

// The table's CHECK constraints allow only known words, so an unknown one is a broken schema.
template<class Value>
Value known(std::optional<Value> value) {
	if (!value) throw std::logic_error("booking_audience holds an unknown value");
	return *value;
}

std::optional<BookingGroup> stored_group(const persistence::Row& row) {
	const std::optional<std::string> kind = row.optional_text("group_kind");
	std::optional<std::string> id = row.optional_text("group_id");
	if (!kind || kind->empty() || !id || id->empty()) return std::nullopt;
	BookingGroup group;
	group.kind = known(group_kind_from(*kind));
	group.name = row.optional_text("group_name").value_or(*id);
	group.id = std::move(*id);
	return group;
}

}

std::optional<BookingAudience> find_audience(persistence::SqlSession& session, BookingResource type,
	const std::string& id) {
	const std::optional<persistence::Row> row = session.get(
		"SELECT * FROM booking_audience WHERE resource_type=? AND resource_id=?", {resource_text(type), id});
	if (!row) return std::nullopt;
	return BookingAudience{known(visibility_from(row->text("visibility"))), stored_group(*row)};
}

BookingAudience read_audience(persistence::SqlSession& session, BookingResource type, const std::string& id) {
	return find_audience(session, type, id).value_or(BookingAudience{});
}

void save_audience(persistence::SqlSession& session, BookingResource type, const std::string& id,
	const BookingAudience& audience) {
	std::optional<std::string> group_kind;
	std::optional<std::string> group_id;
	std::optional<std::string> group_name;
	if (audience.group) {
		group_kind = std::string(to_text(audience.group->kind));
		group_id = audience.group->id;
		group_name = audience.group->name;
	}
	session.run(
		"INSERT INTO booking_audience(resource_type,resource_id,visibility,group_kind,group_id,group_name) "
		"VALUES(?,?,?,?,?,?) ON CONFLICT(resource_type,resource_id) DO UPDATE SET "
		"visibility=excluded.visibility,group_kind=excluded.group_kind,group_id=excluded.group_id,"
		"group_name=excluded.group_name",
		{resource_text(type), id, to_text(audience.visibility), group_kind, group_id, group_name});
}

}
