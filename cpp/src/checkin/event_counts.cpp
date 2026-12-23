#include "checkin/event_counts.hpp"

#include <algorithm>
#include <cmath>

#include "persistence/value_codec.hpp"
#include "portus/id.hpp"

namespace aedilis::checkin {

namespace {

bool is_count(const portus::Json& value) noexcept {
	if (!value.is_number()) return false;
	const double number = value.as_number();
	return number >= 0 && number <= static_cast<double>(persistence::kMaxSafeInteger) && std::trunc(number) == number;
}

}

bool is_event_counts(const portus::Json& value) noexcept {
	return value.is_object()
		&& std::ranges::all_of(value.members(), [](const portus::Json::Member& member) { return is_count(member.second); });
}

std::string insert_event_counts(persistence::SqlSession& session, std::string_view lan_id, const portus::Json& counts,
	std::int64_t now_ms) {
	std::string id = portus::uuidv4();
	session.run("INSERT INTO checkin_event_summary (id, lan_id, counts_json, received_at) VALUES (?, ?, ?, ?)",
		{id, lan_id, counts.dump(), now_ms});
	return id;
}

}
