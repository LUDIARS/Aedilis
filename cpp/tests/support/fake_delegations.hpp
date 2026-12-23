#pragma once
// Cernere as it stands between GLab and Aedilis: it approves one request of GLab for a user, and confirms it once to
// Aedilis, for exactly the same request.
#include <functional>
#include <map>
#include <string>
#include <string_view>

#include "cernere/composite_metadata.hpp"
#include "portus/json.hpp"
#include "support/api_call.hpp"

namespace aedilis::testing {

class FakeDelegations {
public:
	// What Aedilis asks Cernere with. Refers to this object.
	[[nodiscard]] cernere::AuthorityCall function();

	// The call with Cernere's approval of it as the operation action of the user. base is the path before call.path.
	[[nodiscard]] ApiCall approve(ApiCall call, std::string_view base, const std::string& action,
		const std::string& user_id);

	std::string source_project = "glab";	// who asked for the approvals, as Cernere says it
	int asked = 0;							// how often Aedilis wanted a confirmation
	// Runs while Aedilis waits for a confirmation. What it throws is what becomes of the question. May be empty.
	std::function<void()> before_answer;

private:
	struct Approval {
		portus::Json request;
		std::string user_id;
		bool is_used = false;
	};

	[[nodiscard]] portus::Json confirm(const portus::Json& request);

	std::map<std::string, Approval, std::less<>> approvals_;	// by token
};

}
