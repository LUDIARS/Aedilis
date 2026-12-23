#include "checkin/policy_summary.hpp"

#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace aedilis::checkin {

namespace {

// Node reads the whole table and counts in memory. Here the database counts, and one JSON text holds every person,
// because the number of rows in a result is limited. A run of consecutive days has one value of day - row number.
constexpr std::string_view kStreaks =
	"WITH passkey_day AS ("
	"SELECT user_id, floor(checked_in_at::numeric / 86400000)::bigint AS day FROM attendance "
	"GROUP BY user_id, floor(checked_in_at::numeric / 86400000) HAVING bool_and(method = 'passkey')"
	"), numbered AS ("
	"SELECT user_id, day - row_number() OVER (PARTITION BY user_id ORDER BY day) AS run FROM passkey_day"
	"), streak AS ("
	"SELECT user_id, count(*) AS days FROM numbered GROUP BY user_id, run"
	"), longest AS ("
	"SELECT user_id, max(days) AS days FROM streak GROUP BY user_id HAVING max(days) >= ?"
	") SELECT coalesce(json_agg(json_build_object('userId', user_id, 'days', days) ORDER BY user_id), '[]')::text "
	"AS users FROM longest";

// The only row of a statement that always has one.
persistence::Row only_row(std::optional<persistence::Row> row) {
	if (!row) throw std::logic_error("an aggregate without a row");
	return std::move(*row);
}

}

portus::Json attendance_policy_summary(persistence::SqlSession& session, std::int64_t min_days) {
	const persistence::Row staff =
		only_row(session.get("SELECT COUNT(*) AS count FROM attendance WHERE method = 'staff_override'"));
	const persistence::Row streaks = only_row(session.get(kStreaks, {min_days}));
	return portus::Json::object({
		{"staffOverrideCount", staff.integer("count")},
		{"passkeyOnlyStreakUsers", portus::Json::parse(streaks.text("users"))},
	});
}

}
