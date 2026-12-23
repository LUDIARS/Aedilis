#pragma once
// What Aedilis asks Google for (ORGANIZER_SCOPES; meet.md §4.4).
#include <array>
#include <string_view>

namespace aedilis::meet {

// To learn whose account it is.
inline constexpr std::string_view kAccountScopes = "openid email";

// On top of them, to make and set up spaces.
inline constexpr std::array<std::string_view, 2> kSpaceScopes = {
	"https://www.googleapis.com/auth/meetings.space.created",
	"https://www.googleapis.com/auth/meetings.space.settings",
};

}
