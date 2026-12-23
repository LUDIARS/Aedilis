#pragma once
// A Cernere authority with the rules of test/fixtures/meeting-authority.ts, behind the real guards.
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "cernere/composite_metadata.hpp"
#include "portus/json.hpp"

namespace aedilis::testing {

// Knows the grant "project-token" of the user "cr-organizer" and those of add_grant. A grant can be bound to one
// session only.
class FakeAuthority {
public:
	FakeAuthority();

	struct Call {
		std::string action;
		portus::Json body;
	};

	[[nodiscard]] cernere::AuthorityCall function();
	void add_grant(std::string token, std::string user_id);
	// Change the answer to one action, after the rules have accepted the call. change may also throw, or do what
	// happens elsewhere while Cernere is asked.
	void override_answer(std::string action, std::function<void(portus::Json& answer)> change);
	[[nodiscard]] const std::vector<Call>& calls() const noexcept { return calls_; }
	[[nodiscard]] std::vector<std::string> actions() const;

private:
	struct Grant {
		std::string user_id;
		std::string binding;	// "" until it is bound
		bool is_revoked = false;
	};

	[[nodiscard]] portus::Json answer(std::string_view action, const portus::Json& body);

	std::vector<Call> calls_;
	std::map<std::string, Grant, std::less<>> grants_ = {{"project-token", {"cr-organizer", "", false}}};
	// One expiry for every answer, as in the fixture: checking a session does not extend it.
	std::string expires_at_;
	std::string changed_action_;
	std::function<void(portus::Json&)> change_;
};

}
