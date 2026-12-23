// The stored form of an audience (auth.md §3). The database is a stand-in; its constraints are not tested here.
#include "booking_access/audience_store.hpp"

#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "persistence/database.hpp"
#include "persistence/value_codec.hpp"
#include "support/fake_database.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::booking_access;
using aedilis::persistence::kOidText;
using aedilis::testing::FakePool;

using Values = std::vector<std::optional<std::string>>;

// A database whose only booking_audience row, if any, has these values.
aedilis::persistence::Database stored(std::optional<std::vector<portus::DbText>> row) {
	return aedilis::persistence::Database(
		std::make_shared<FakePool>([row = std::move(row)](const portus::DbQuery& query, portus::DbResult& result) {
			if (!query.sql.contains("FROM booking_audience")) return;
			const std::initializer_list<portus::DbColumnView> columns = {{"visibility", kOidText},
				{"group_kind", kOidText}, {"group_id", kOidText}, {"group_name", kOidText}};
			if (row) {
				aedilis::testing::answer(result, columns, {*row});
			} else {
				aedilis::testing::answer(result, columns, {});
			}
		}));
}

BookingAudience read_stored(std::optional<std::vector<portus::DbText>> row) {
	auto database = stored(std::move(row));
	return read_audience(database, BookingResource::Reservation, "one");
}

Values saved_values(BookingResource type, const BookingAudience& audience) {
	Values values;
	aedilis::persistence::Database database(
		std::make_shared<FakePool>([&values](const portus::DbQuery& query, portus::DbResult& result) {
			if (!query.sql.starts_with("INSERT INTO booking_audience")) return;
			for (const portus::DbText& value : query.params) {
				values.push_back(value ? std::optional<std::string>(*value) : std::nullopt);
			}
			result.set_affected_rows(1);
		}));
	save_audience(database, type, "same-id", audience);
	return values;
}

}

AEDILIS_TEST(booking_without_an_audience_row_is_public) {
	CHECK(read_stored(std::nullopt) == BookingAudience{});
	auto database = stored(std::nullopt);
	CHECK(!find_audience(database, BookingResource::Reservation, "one"));
}

AEDILIS_TEST(stored_audience_is_read) {
	using Row = std::vector<portus::DbText>;
	const BookingGroup team{GroupKind::Team, "project-a", "A"};
	CHECK(read_stored(Row{"internal", "team", "project-a", "A"}) == (BookingAudience{Visibility::Internal, team}));
	CHECK(read_stored(Row{"private", std::nullopt, std::nullopt, std::nullopt})
		== (BookingAudience{Visibility::Private, std::nullopt}));
	// The name is optional in the table.
	CHECK(read_stored(Row{"internal", "team", "project-a", std::nullopt}).group->name == "project-a");
}

AEDILIS_TEST(audience_is_saved_per_resource_type) {
	const BookingGroup team{GroupKind::Team, "project-a", "A"};
	CHECK(saved_values(BookingResource::Reservation, {Visibility::Internal, team})
		== Values({"reservation", "same-id", "internal", "team", "project-a", "A"}));
	CHECK(saved_values(BookingResource::Meeting, {Visibility::Private, std::nullopt})
		== Values({"meeting", "same-id", "private", std::nullopt, std::nullopt, std::nullopt}));
}
