#pragma once
// What the operator of a site asks of a check-in (checkin.md §6, §7.5).
#include <cstdint>
#include <optional>
#include <string_view>

#include "checkin/attendance.hpp"

namespace aedilis::checkin {

struct CheckinPolicy {
	Assurance min_assurance = Assurance::Medium;
	// Days in a row with nothing but a passkey after which the administrators' list names a person.
	std::int64_t passkey_streak_warning = 5;

	[[nodiscard]] bool operator==(const CheckinPolicy&) const = default;
};

// From CHECKIN_MIN_ASSURANCE and CHECKIN_PASSKEY_STREAK_WARN. A value that is missing or makes no sense keeps the
// default. The second is read as JavaScript's Number() does.
[[nodiscard]] CheckinPolicy read_checkin_policy(std::optional<std::string_view> min_assurance,
	std::optional<std::string_view> passkey_streak_warning);

}
