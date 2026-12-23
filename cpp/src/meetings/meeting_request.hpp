#pragma once
// One request to the meeting API as its handler gets it, and the rows of the route table.
#include <optional>
#include <string>

#include "meetings/meeting_actor.hpp"
#include "meetings/meeting_services.hpp"
#include "persistence/sql_session.hpp"
#include "portus/http.hpp"
#include "portus/http_message.hpp"

namespace aedilis::meetings {

struct MeetingRequest {
	const portus::RequestContext& ctx;
	// The database, or the transaction that a request with a meeting session or from GLab runs in.
	persistence::SqlSession& database;
	MeetingActor actor;					// empty on routes that do not ask who calls
	portus::HeaderList& reply_headers;	// cookies; they are sent with a refusal too

	[[nodiscard]] const std::string& meeting_id() const { return ctx.params.at("id").as_string(); }
};

// Throws MeetingRefusal for a request it refuses. A portus::JsonError becomes 400, anything else 503.
using MeetingHandler = portus::Reply (*)(const MeetingServices& services, MeetingRequest& request);

// Asks another service what the handler relies on, before the request gets its transaction. user_id is the caller's.
// Throws as a MeetingHandler does.
using MeetingPreparation = void (*)(const MeetingServices& services, const portus::RequestContext& ctx,
	const std::optional<std::string>& user_id);

// What is checked before the handler.
enum class MeetingAccess {
	Login,		// nothing: the routes that make or end a meeting session, and the public settings
	Anybody,	// the meeting session, if the browser has one
	Actor,		// Anybody, and the handler gets to know who calls
	Reader,		// Actor, who may see the meeting {id}
	GlabEvent,	// Reader, through GLab
};

struct MeetingRoute {
	const char* method;
	const char* path;	// after "/api/meetings"
	MeetingAccess access;
	MeetingHandler handler;
	MeetingPreparation prepare = nullptr;	// may be null
};

}
