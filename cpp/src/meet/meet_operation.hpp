#pragma once
// What a running request has to keep in order to go on (MeetOperation; meet.md §7.13).
#include <cstdint>
#include <functional>
#include <optional>

#include "portus/net.hpp"

namespace aedilis::meet {

// The default is the operation of a direct request. It goes on whatever happens to its connection, so that a space
// Google has made is not lost. One that GLab delegated ends with the delegation.
struct MeetOperation {
	// Throws when the request may do nothing more. Called right before each change and each call to Google.
	std::function<void()> assert_current = [] {};
	// Both break off a call to Google that is under way.
	std::optional<std::int64_t> expires_at;
	portus::FetchCancelFlag cancel;	// null: never
};

}
