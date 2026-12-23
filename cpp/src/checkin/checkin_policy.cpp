#include "checkin/checkin_policy.hpp"

#include <algorithm>
#include <cmath>

#include "persistence/value_codec.hpp"
#include "portus/text.hpp"

namespace aedilis::checkin {

CheckinPolicy read_checkin_policy(std::optional<std::string_view> min_assurance,
	std::optional<std::string_view> passkey_streak_warning) {
	CheckinPolicy policy;
	if (min_assurance) {
		policy.min_assurance = assurance_from(portus::ecma_trim(*min_assurance)).value_or(policy.min_assurance);
	}
	const std::optional<double> days =
		passkey_streak_warning ? portus::js_number(*passkey_streak_warning) : std::nullopt;
	if (days && std::isfinite(*days) && std::trunc(*days) == *days && *days > 0) {
		// No streak reaches the cap, and every number up to it fits the integer.
		policy.passkey_streak_warning =
			static_cast<std::int64_t>(std::min(*days, static_cast<double>(persistence::kMaxSafeInteger)));
	}
	return policy;
}

}
