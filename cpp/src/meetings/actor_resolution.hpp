#pragma once
// Who a request to the meetings or to managed Meet acts as (actorFor, registeredActor, ensureActor and linkActor in
// identity.ts; meetings-session.md §7.6–§7.8). Every function throws persistence::DatabaseError.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "auth/token_verifier.hpp"
#include "booking_access/booking_group.hpp"
#include "booking_access/request_principal.hpp"
#include "meetings/meeting_actor.hpp"
#include "persistence/sql_session.hpp"
#include "portus/http.hpp"
#include "portus/http_message.hpp"

namespace aedilis::meetings {

// The actor of a principal that has been verified elsewhere: the identities linked to the user, without any cookie.
[[nodiscard]] MeetingActor registered_actor(persistence::SqlSession& session,
	booking_access::BookingPrincipal principal);

// The caller. A Discord participant of the meeting in the path variable "id" comes first, unless there is a meeting
// session. Otherwise it is the user of the identity that counts on this path, and the browser's own identity is
// added while nobody has linked it. context_secret is GLAB_AEDILIS_CONTEXT_SECRET.
// Throws booking_access::InvalidBookingContext.
[[nodiscard]] MeetingActor resolve_actor(persistence::SqlSession& session, const portus::RequestContext& ctx,
	const booking_access::RouteIdentities& identities, const auth::TokenVerifier& tokens,
	std::string_view context_secret);

// Give the actor an identity, if there is none yet. A guest's browser gets a cookie for it, added to reply_headers.
void ensure_identity(persistence::SqlSession& session, MeetingActor& actor, bool is_https,
	portus::HeaderList& reply_headers, std::int64_t now_ms);

// Give the browser's own identity, with its meetings and answers, to the signed-in user, and drop its cookie. Call it
// in a transaction. Throws MeetingRefusal: 401 without a login, 409 when the identity belongs to another user.
void link_browser(persistence::SqlSession& session, const portus::Headers& headers, const MeetingActor& actor,
	bool is_https, portus::HeaderList& reply_headers, std::int64_t now_ms);

}
