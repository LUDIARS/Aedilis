#pragma once
// One request to managed Meet as its handler gets it.
#include <string>

#include "meet/meet_caller.hpp"
#include "meet/meet_operation.hpp"
#include "meet/meet_services.hpp"
#include "portus/http.hpp"
#include "portus/http_message.hpp"

namespace aedilis::meet {

struct MeetRequest {
	const portus::RequestContext& ctx;
	MeetCaller caller;
	MeetOperation operation;
	portus::HeaderList& reply_headers;	// cookies; they are sent with a refusal too

	[[nodiscard]] const std::string& user_id() const noexcept { return caller.identity.user_id; }
	[[nodiscard]] const std::string& path_text(const char* name) const { return ctx.params.at(name).as_string(); }
};

// Throws meetings::MeetingRefusal for a request it refuses. Anything else becomes a 503.
using MeetHandler = portus::Reply (*)(const MeetServices& services, MeetRequest& request);

}
