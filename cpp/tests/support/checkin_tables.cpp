#include "support/checkin_tables.hpp"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <ranges>
#include <stdexcept>
#include <utility>

#include "support/sql_values.hpp"

namespace aedilis::testing {

namespace {

using checkin::Gateway;
using persistence::Cell;
using persistence::ColumnNames;
using persistence::Row;
using persistence::SqlValue;
using persistence::SqlValues;
using reservation::Reservation;

std::vector<Row> gateway_rows(const std::vector<Gateway>& gateways) {
	const auto names = std::make_shared<const ColumnNames>(
		ColumnNames{"lan_id", "public_key_pem", "facility_id", "label", "token_hash", "created_at"});
	std::vector<Row> rows;
	for (const Gateway& item : gateways) {
		rows.emplace_back(names, std::vector<Cell>{item.lan_id, item.public_key_pem, item.facility_id, item.label,
			item.token_hash, item.created_at});
	}
	return rows;
}

std::vector<Row> select_gateways(std::vector<Gateway> gateways, std::string_view sql, const SqlValues& values) {
	if (sql.contains("WHERE lan_id = ?")) {
		std::erase_if(gateways, [&](const Gateway& item) { return item.lan_id != text_of(values.at(0)); });
	} else if (sql.contains("WHERE token_hash = ?")) {
		std::erase_if(gateways, [&](const Gateway& item) { return item.token_hash != text_of(values.at(0)); });
	} else {
		std::ranges::stable_sort(gateways, {}, &Gateway::created_at);
	}
	return gateway_rows(gateways);
}

std::vector<Row> attendance_rows(const std::vector<StoredAttendance>& attendance, std::size_t limit) {
	const auto names = std::make_shared<const ColumnNames>(ColumnNames{"id", "user_id", "facility_id", "lan_id",
		"checked_in_at", "reservation_id", "nonce", "method", "assurance", "created_at"});
	std::vector<Row> rows;
	for (const StoredAttendance& item : attendance) {
		if (rows.size() == limit) break;
		rows.emplace_back(names, std::vector<Cell>{item.id, item.record.user_id, item.record.facility_id,
			item.record.lan_id, item.record.checked_in_at, optional_cell(item.record.reservation_id), item.record.nonce,
			std::string(to_text(item.record.method)), std::string(to_text(item.record.assurance)), item.created_at});
	}
	return rows;
}

// The conditions of a list, each taking the next value.
std::vector<Row> select_attendance(std::vector<StoredAttendance> found, std::string_view sql, const SqlValues& values) {
	std::size_t next = 0;
	const auto keep = [&](std::string_view condition, auto&& matches) {
		if (!sql.contains(condition)) return;
		const SqlValue& value = values.at(next++);
		std::erase_if(found, [&](const StoredAttendance& item) { return !matches(item.record, value); });
	};
	keep("user_id = ?", [](const checkin::NewAttendance& item, const SqlValue& value) {
		return item.user_id == text_of(value);
	});
	keep("facility_id = ?", [](const checkin::NewAttendance& item, const SqlValue& value) {
		return item.facility_id == text_of(value);
	});
	keep("checked_in_at >= ?", [](const checkin::NewAttendance& item, const SqlValue& value) {
		return item.checked_in_at >= number_of(value);
	});
	keep("checked_in_at < ?", [](const checkin::NewAttendance& item, const SqlValue& value) {
		return item.checked_in_at < number_of(value);
	});
	std::ranges::stable_sort(found, std::ranges::greater(),
		[](const StoredAttendance& item) { return item.record.checked_in_at; });
	return attendance_rows(found, sql.contains("LIMIT 200") ? 200 : 500);
}

// The latest confirmed reservation of a person at a facility that covers a time.
std::vector<Row> select_covering_reservation(const std::vector<Reservation>& reservations, const SqlValues& values) {
	const Reservation* latest = nullptr;
	for (const Reservation& item : reservations) {
		const bool matches = item.owner_user_id == text_of(values.at(0)) && item.facility_id == text_of(values.at(1))
			&& item.state == reservation::kConfirmed && item.time.start_at <= number_of(values.at(2))
			&& item.time.end_at > number_of(values.at(3));
		if (matches && (!latest || item.time.start_at > latest->time.start_at)) latest = &item;
	}
	return latest ? one_row({"id"}, {latest->id}) : std::vector<Row>();
}

// The columns of an INSERT with their values. A literal value is stored without its quotes.
StoredColumns inserted_columns(std::string_view sql, const SqlValues& values) {
	const auto list = [](std::string_view text) {
		std::vector<std::string> items;
		for (const auto part : text.substr(0, text.find(')')) | std::views::split(std::string_view(", "))) {
			items.emplace_back(std::string_view(part));
		}
		return items;
	};
	const std::vector<std::string> names = list(sql.substr(sql.find('(') + 1));
	const std::vector<std::string> literals = list(sql.substr(sql.find("VALUES (") + 8));
	StoredColumns columns;
	std::size_t next = 0;
	for (std::size_t i = 0; i < names.size(); ++i) {
		const std::string& literal = literals.at(i);
		columns[names[i]] = literal == "?" ? text_of(values.at(next++)) : literal.substr(1, literal.size() - 2);
	}
	return columns;
}

bool is_same_use(const StoredColumns& left, const StoredColumns& right) {
	return left.at("photo_sha256") == right.at("photo_sha256")
		|| (left.at("user_id") == right.at("user_id") && left.at("exif_taken_at") == right.at("exif_taken_at"));
}

StoredAttendance inserted_attendance(const SqlValues& values) {
	StoredAttendance item;
	item.id = text_of(values.at(0));
	item.record.user_id = text_of(values.at(1));
	item.record.facility_id = text_of(values.at(2));
	item.record.lan_id = text_of(values.at(3));
	item.record.checked_in_at = number_of(values.at(4));
	item.record.reservation_id = optional_text_of(values.at(5));
	item.record.nonce = text_of(values.at(6));
	item.record.method = checkin::checkin_method_from(text_of(values.at(7))).value();
	item.record.assurance = checkin::assurance_from(text_of(values.at(8))).value();
	item.created_at = number_of(values.at(9));
	return item;
}

void save_gateway_row(std::vector<Gateway>& gateways, const SqlValues& values) {
	Gateway gateway{.lan_id = text_of(values.at(0)), .public_key_pem = text_of(values.at(1)),
		.facility_id = text_of(values.at(2)), .label = text_of(values.at(3)), .token_hash = text_of(values.at(4)),
		.created_at = number_of(values.at(5))};
	const auto known = std::ranges::find(gateways, gateway.lan_id, &Gateway::lan_id);
	if (known == gateways.end()) {
		gateways.push_back(std::move(gateway));
		return;
	}
	gateway.created_at = known->created_at;
	*known = std::move(gateway);
}

}

std::vector<Row> CheckinTables::all(std::string_view sql, const SqlValues& values) {
	if (sql.contains("FROM gateway_registry")) return select_gateways(rows.gateways, sql, values);
	if (sql.contains("FROM longest")) {
		asked_streak_days = number_of(values.at(0));
		return one_row({"users"}, {streaks});
	}
	if (sql.contains("method = 'staff_override'")) {
		return one_row({"count"}, {static_cast<std::int64_t>(std::ranges::count(rows.attendance,
			checkin::CheckinMethod::StaffOverride, [](const StoredAttendance& item) { return item.record.method; }))});
	}
	if (sql.contains("FROM attendance")) return select_attendance(rows.attendance, sql, values);
	if (sql.contains("FROM gps_checkin_photo")) {
		const StoredColumns asked{{"photo_sha256", text_of(values.at(0))}, {"user_id", text_of(values.at(1))},
			{"exif_taken_at", text_of(values.at(2))}};
		const bool found =
			std::ranges::any_of(rows.photos, [&](const StoredColumns& photo) { return is_same_use(photo, asked); });
		return found ? one_row({"found"}, {std::int64_t{1}}) : std::vector<Row>();
	}
	if (sql.starts_with("SELECT id FROM reservation")) return select_covering_reservation(rows.reservations, values);
	throw std::logic_error("CheckinTables does not know this query: " + std::string(sql));
}

std::uint64_t CheckinTables::run(std::string_view sql, const SqlValues& values) {
	if (sql.starts_with("INSERT INTO gateway_registry")) {
		save_gateway_row(rows.gateways, values);
		return 1;
	}
	if (sql.starts_with("INSERT INTO attendance")) {
		StoredAttendance added = inserted_attendance(values);
		const bool is_replay = std::ranges::any_of(rows.attendance,
			[&](const StoredAttendance& item) { return item.record.nonce == added.record.nonce; });
		if (is_replay) return 0;
		rows.attendance.push_back(std::move(added));
		return 1;
	}
	if (sql.starts_with("INSERT INTO gps_checkin_photo")) {
		StoredColumns added = inserted_columns(sql, values);
		if (std::ranges::any_of(rows.photos, [&](const StoredColumns& photo) { return is_same_use(photo, added); })) {
			return 0;
		}
		rows.photos.push_back(std::move(added));
		return 1;
	}
	if (sql.starts_with("INSERT INTO checkin_event_summary")) {
		rows.event_summaries.push_back(inserted_columns(sql, values));
		return 1;
	}
	throw std::logic_error("CheckinTables does not know this command: " + std::string(sql));
}

void CheckinTables::run_transaction(const std::function<void(persistence::SqlSession&)>& work) {
	if (before_transaction) before_transaction();
	Rows before = rows;
	try {
		work(*this);
	} catch (...) {
		rows = std::move(before);
		throw;
	}
}

}
