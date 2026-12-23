#pragma once
// The counts of events a gateway reports, without people or pictures (checkin.md §2.5, §7.12).
#include <cstdint>
#include <string>
#include <string_view>

#include "persistence/sql_session.hpp"
#include "portus/json.hpp"

namespace aedilis::checkin {

// An object whose values are all whole numbers from 0 to 2^53 − 1. The keys are free; {} is one.
[[nodiscard]] bool is_event_counts(const portus::Json& value) noexcept;

// Store counts as JSON.stringify writes them. Returns the ID of the new row. Throws persistence::DatabaseError.
[[nodiscard]] std::string insert_event_counts(persistence::SqlSession& session, std::string_view lan_id,
	const portus::Json& counts, std::int64_t now_ms);

}
