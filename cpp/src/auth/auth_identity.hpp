#pragma once
// Who is calling, whichever way it was proved: a Cernere token, a GLab delegation or a meeting session
// (auth.md §2.3.2).
#include <functional>
#include <optional>
#include <set>
#include <string>

namespace aedilis::auth {

struct AuthIdentity {
	std::string user_id;	// Cernere `sub`, never empty
	std::string role;
	std::optional<std::string> display_name;
	std::optional<std::string> project_key;
	bool is_admin = false;

	[[nodiscard]] bool operator==(const AuthIdentity&) const = default;
};

// Cernere user IDs, compared exactly.
using UserIds = std::set<std::string, std::less<>>;

}
