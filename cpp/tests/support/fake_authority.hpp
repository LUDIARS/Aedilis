#pragma once
// A Cernere authority with the rules of test/fixtures/meeting-authority.ts, behind the real guards.
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "cernere/composite_metadata.hpp"
#include "portus/json.hpp"

namespace aedilis::testing {

// Knows one grant, "project-token", of the user "cr-organizer". It can be bound to one session only.
class FakeAuthority {
public:
	struct Call {
		std::string action;
		portus::Json body;
	};

	[[nodiscard]] cernere::AuthorityCall function();
	// Change the answer to one action, after the rules have accepted the call.
	void override_answer(std::string action, std::function<void(portus::Json& answer)> change);
	[[nodiscard]] const std::vector<Call>& calls() const noexcept { return calls_; }
	[[nodiscard]] std::vector<std::string> actions() const;

private:
	[[nodiscard]] portus::Json answer(std::string_view action, const portus::Json& body);

	std::vector<Call> calls_;
	std::string binding_;
	bool is_revoked_ = false;
	std::string changed_action_;
	std::function<void(portus::Json&)> change_;
};

}
