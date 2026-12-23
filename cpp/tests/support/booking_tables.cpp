#include "support/booking_tables.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <initializer_list>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>

#include "persistence/db_error.hpp"
#include "support/test.hpp"

namespace aedilis::testing {

namespace {

using persistence::Cell;
using persistence::ColumnNames;
using persistence::Row;
using persistence::SqlValue;
using persistence::SqlValues;
using reservation::Reservation;

std::string text_of(const SqlValue& value) {
	return std::string(value.view().value_or(std::string_view()));
}

std::int64_t number_of(const SqlValue& value) {
	const std::string text = text_of(value);
	std::int64_t number = 0;
	const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
	if (error != std::errc() || end != text.data() + text.size()) throw std::logic_error("not a number: " + text);
	return number;
}

Cell optional_cell(const std::optional<std::string>& text) {
	return text ? Cell(*text) : Cell(nullptr);
}

std::vector<Row> one_row(std::initializer_list<const char*> names, std::vector<Cell> cells) {
	std::vector<Row> rows;
	rows.emplace_back(std::make_shared<const ColumnNames>(names.begin(), names.end()), std::move(cells));
	return rows;
}

std::vector<Row> reservation_rows(std::vector<Reservation> reservations, std::size_t limit) {
	const auto names = std::make_shared<const ColumnNames>(ColumnNames{"id", "facility_id", "owner_user_id",
		"start_at", "end_at", "purpose", "state", "created_at", "updated_at"});
	if (reservations.size() > limit) reservations.resize(limit);
	std::vector<Row> rows;
	for (const Reservation& item : reservations) {
		rows.emplace_back(names, std::vector<Cell>{item.id, item.facility_id, item.owner_user_id, item.time.start_at,
			item.time.end_at, item.purpose, item.state, item.created_at, item.updated_at});
	}
	return rows;
}

// The conditions of a list, each taking the next value.
std::vector<Reservation> matching(const std::vector<Reservation>& reservations, std::string_view sql,
	const SqlValues& values) {
	std::vector<Reservation> found = reservations;
	std::erase_if(found, [](const Reservation& item) { return item.is_cancelled(); });
	std::size_t next = 0;
	const auto keep = [&](std::string_view condition, auto&& matches) {
		if (!sql.contains(condition)) return;
		const SqlValue& value = values.at(next++);
		std::erase_if(found, [&](const Reservation& item) { return !matches(item, value); });
	};
	keep("owner_user_id = ?", [](const Reservation& item, const SqlValue& value) {
		return item.owner_user_id == text_of(value);
	});
	keep("facility_id = ?", [](const Reservation& item, const SqlValue& value) {
		return item.facility_id == text_of(value);
	});
	keep("end_at > ?", [](const Reservation& item, const SqlValue& value) {
		return item.time.end_at > number_of(value);
	});
	keep("start_at < ?", [](const Reservation& item, const SqlValue& value) {
		return item.time.start_at < number_of(value);
	});
	std::ranges::stable_sort(found, {}, [](const Reservation& item) { return item.time.start_at; });
	if (sql.contains("start_at DESC")) std::ranges::reverse(found);
	return found;
}

bool overlaps(const Reservation& item, const SqlValues& values) {
	return item.facility_id == text_of(values.at(0)) && !item.is_cancelled()
		&& item.time.start_at < number_of(values.at(1)) && item.time.end_at > number_of(values.at(2))
		&& item.id != text_of(values.at(3));
}

booking_access::BookingAudience audience_of(const SqlValues& values) {
	booking_access::BookingAudience audience;
	audience.visibility = booking_access::visibility_from(text_of(values.at(2))).value();
	if (values.at(3).view()) {
		audience.group = booking_access::BookingGroup{
			booking_access::group_kind_from(text_of(values.at(3))).value(), text_of(values.at(4)), text_of(values.at(5))};
	}
	return audience;
}

Reservation inserted_reservation(const SqlValues& values) {
	Reservation item;
	item.id = text_of(values.at(0));
	item.facility_id = text_of(values.at(1));
	item.owner_user_id = text_of(values.at(2));
	item.time = {number_of(values.at(3)), number_of(values.at(4))};
	item.purpose = text_of(values.at(5));
	item.state = text_of(values.at(6));
	item.created_at = number_of(values.at(7));
	item.updated_at = number_of(values.at(8));
	return item;
}

}

const Reservation& BookingTables::stored(std::string_view id) const {
	static const Reservation kMissing;
	const auto found = std::ranges::find(rows.reservations, id, &Reservation::id);
	if (found != rows.reservations.end()) return *found;
	report_failure(__FILE__, __LINE__, "reservation is not stored");
	return kMissing;
}

std::vector<Row> BookingTables::all(std::string_view sql, const SqlValues& values) {
	fail_if_asked(sql);
	if (sql.contains("FROM facility_cache")) {
		const auto found = rows.facilities.find(text_of(values.at(0)));
		if (found == rows.facilities.end()) return {};
		const facility::CachedFacility& cached = found->second.cached;
		return one_row({"display_name", "allow_overlap"},
			{cached.display_name, std::int64_t{cached.allows_overlap ? 1 : 0}});
	}
	if (sql.contains("FROM user_display_cache")) {
		const auto found = rows.names.find(text_of(values.at(0)));
		if (found == rows.names.end()) return {};
		return one_row({"name"}, {found->second});
	}
	if (sql.contains("FROM meeting_facility_reservation")) {
		const auto found = rows.meetings.find(text_of(values.at(0)));
		if (found == rows.meetings.end()) return {};
		return one_row({"meeting_id"}, {found->second});
	}
	if (sql.contains("FROM booking_audience")) {
		const auto found = rows.audiences.find(text_of(values.at(1)));
		if (found == rows.audiences.end()) return {};
		const booking_access::BookingAudience& audience = found->second;
		std::optional<std::string> kind;
		std::optional<std::string> id;
		std::optional<std::string> name;
		if (audience.group) {
			kind = std::string(booking_access::to_text(audience.group->kind));
			id = audience.group->id;
			name = audience.group->name;
		}
		return one_row({"visibility", "group_kind", "group_id", "group_name"},
			{std::string(booking_access::to_text(audience.visibility)), optional_cell(kind), optional_cell(id),
				optional_cell(name)});
	}
	if (sql.starts_with("SELECT 1 AS found FROM reservation")) {
		const bool found =
			std::ranges::any_of(rows.reservations, [&](const Reservation& item) { return overlaps(item, values); });
		return found ? one_row({"found"}, {std::int64_t{1}}) : std::vector<Row>();
	}
	if (sql.contains("FROM reservation WHERE id = ?")) {
		std::vector<Reservation> found = rows.reservations;
		std::erase_if(found, [&](const Reservation& item) { return item.id != text_of(values.at(0)); });
		return reservation_rows(std::move(found), 1);
	}
	if (sql.contains("FROM reservation WHERE")) {
		return reservation_rows(matching(rows.reservations, sql, values), sql.contains("LIMIT 200") ? 200 : 500);
	}
	throw std::logic_error("BookingTables does not know this query: " + std::string(sql));
}

std::uint64_t BookingTables::run(std::string_view sql, const SqlValues& values) {
	fail_if_asked(sql);
	if (sql.starts_with("INSERT INTO facility_cache")) {
		const std::string id = text_of(values.at(0));
		const bool is_new = !rows.facilities.contains(id);
		FacilityRow& row = rows.facilities[id];
		row.cached.display_name = text_of(values.at(1));
		row.source = text_of(values.at(2));
		if (is_new || sql.contains("allow_overlap = excluded")) row.cached.allows_overlap = number_of(values.at(3)) != 0;
		row.raw_json = text_of(values.at(4));
		return 1;
	}
	if (sql.starts_with("UPDATE facility_cache SET allow_overlap = ? WHERE facility_id = ?")) {
		const auto found = rows.facilities.find(text_of(values.at(1)));
		if (found == rows.facilities.end()) return 0;
		found->second.cached.allows_overlap = number_of(values.at(0)) != 0;
		return 1;
	}
	if (sql.starts_with("INSERT INTO reservation ")) {
		rows.reservations.push_back(inserted_reservation(values));
		return 1;
	}
	if (sql.starts_with("UPDATE reservation SET")) {
		const auto found = std::ranges::find(rows.reservations, text_of(values.at(5)), &Reservation::id);
		if (found == rows.reservations.end()) return 0;
		found->time = {number_of(values.at(0)), number_of(values.at(1))};
		found->purpose = text_of(values.at(2));
		found->state = text_of(values.at(3));
		found->updated_at = number_of(values.at(4));
		return 1;
	}
	if (sql.starts_with("INSERT INTO booking_audience")) {
		rows.audiences[text_of(values.at(1))] = audience_of(values);
		return 1;
	}
	throw std::logic_error("BookingTables does not know this command: " + std::string(sql));
}

void BookingTables::run_transaction(const std::function<void(persistence::SqlSession&)>& work) {
	if (before_transaction) before_transaction();
	Rows before = rows;
	try {
		work(*this);
	} catch (...) {
		rows = std::move(before);
		throw;
	}
}

void BookingTables::fail_if_asked(std::string_view sql) const {
	if (!failing_text.empty() && sql.contains(failing_text)) throw persistence::DatabaseError("");
}

}
