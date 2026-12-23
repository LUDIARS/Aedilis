#include "meet/meet_answer.hpp"

#include <exception>
#include <expected>
#include <functional>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "auth/authenticated_route.hpp"
#include "auth/request_token.hpp"
#include "http/node_reply.hpp"
#include "meet/meet_gate.hpp"
#include "meetings/failure_name.hpp"
#include "meetings/meeting_refusal.hpp"
#include "portus/json.hpp"

namespace aedilis::meet {

namespace {

// The replies that every request has in common. perform gets the headers to add to its reply.
portus::Reply answer(const MeetServices& services,
	const std::function<portus::Reply(portus::HeaderList& reply_headers)>& perform) {
	portus::HeaderList reply_headers = {{"Cache-Control", "no-store"}, {"Referrer-Policy", "no-referrer"}};
	portus::Reply reply;
	try {
		reply = perform(reply_headers);
	} catch (const meetings::MeetingRefusal& refusal) {
		reply = http::error_reply(refusal.status(), refusal.what());
	} catch (const portus::JsonError&) {
		reply = http::error_reply(503, kMeetFailure);	// a body that is not JSON; Node answers it like any failure
	} catch (const auth::MalformedTokenCookie&) {
		reply = http::error_reply(503, kMeetFailure);
	} catch (const std::exception& error) {
		services.log.error("[meet] request failed " + std::string(meetings::failure_name(error)));
		reply = http::error_reply(503, kMeetFailure);
	}
	reply.headers.insert(reply.headers.end(), std::make_move_iterator(reply_headers.begin()),
		std::make_move_iterator(reply_headers.end()));
	return reply;
}

}

portus::Reply answer_meet_request(const MeetServices& services, MeetHandler handler,
	const portus::RequestContext& ctx) {
	return answer(services, [&](portus::HeaderList& reply_headers) -> portus::Reply {
		std::optional<std::vector<booking_access::BookingGroup>> groups = glab_groups(services, ctx, {});
		require_trusted_request(ctx, groups.has_value(), services.config.public_origin);
		std::expected<auth::AuthIdentity, portus::Reply> caller = auth::authenticate(ctx.headers, *services.tokens);
		if (!caller) return std::move(caller.error());
		require_own_project(*caller);
		MeetRequest request{ctx, {std::move(*caller), std::move(groups)}, {}, reply_headers};
		return handler(services, request);
	});
}

portus::Reply answer_delegated_meet_request(const MeetServices& services, MeetHandler handler,
	const portus::RequestContext& ctx, const auth::AuthIdentity& caller, const MeetOperation& operation) {
	return answer(services, [&](portus::HeaderList& reply_headers) {
		std::optional<std::vector<booking_access::BookingGroup>> groups =
			glab_groups(services, ctx, {.authenticated = caller});
		require_trusted_request(ctx, groups.has_value(), services.config.public_origin);
		require_own_project(caller);
		MeetRequest request{ctx, {caller, std::move(groups)}, operation, reply_headers};
		return handler(services, request);
	});
}

}
