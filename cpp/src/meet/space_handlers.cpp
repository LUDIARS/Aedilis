#include "meet/space_handlers.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "http/node_reply.hpp"
#include "meet/organizer_store.hpp"
#include "meet/space_store.hpp"
#include "meetings/actor_resolution.hpp"
#include "meetings/body_fields.hpp"
#include "meetings/meeting_guard.hpp"
#include "meetings/meeting_refusal.hpp"

namespace aedilis::meet {

namespace {

using meetings::MeetingRefusal;
using persistence::SqlSession;

// [A-Za-z0-9_-]{1,100}
bool is_event_id(std::string_view text) {
	constexpr std::size_t kMaxLength = 100;
	return !text.empty() && text.size() <= kMaxLength && std::ranges::all_of(text, [](char c) {
		return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
	});
}

// The event in the path. GLab decides who may see it; we only make sure that the request comes through GLab.
SpaceOwner requested_event(const MeetRequest& request) {
	if (!request.caller.is_from_glab()) throw MeetingRefusal(403, "GLabからの依頼を確認できません");
	const std::string& id = request.path_text("id");
	if (request.path_text("kind") != "glab-event" || !is_event_id(id)) {
		throw MeetingRefusal(404, "予定が見つかりません");
	}
	return {SpaceKind::GlabEvent, id};
}

// The organization an event is held for. Every member may name it; its representative's account hosts the space.
std::optional<std::string> requested_organization(const MeetRequest& request) {
	const portus::Json input = meetings::object_body(request.ctx);
	const portus::Json* const id = input.find("organizationId");
	if (!id) return std::nullopt;
	if (!id->is_string() || !request.caller.is_member_of(id->as_string())) {
		throw MeetingRefusal(403, "所属する組織を選んでください");
	}
	return id->as_string();
}

meetings::MeetingActor actor_of(SqlSession& session, const MeetServices& services, const MeetRequest& request) {
	return meetings::resolve_actor(session, request.ctx, {.authenticated = request.caller.identity},
		*services.tokens, services.booking_context_secret);
}

}

void require_online_meeting(const meetings::Meeting& meeting) {
	if (!meeting.is_online_allowed || meeting.is_cancelled()) {
		throw MeetingRefusal(409, "オンライン参加を有効にした会議で作成できます");
	}
}

portus::Reply get_event_space(const MeetServices& services, MeetRequest& request) {
	return http::json_reply(space_json(find_space(*services.database, requested_event(request))));
}

portus::Reply post_event_space(const MeetServices& services, MeetRequest& request) {
	const SpaceOwner event = requested_event(request);
	const std::optional<std::string> organization = requested_organization(request);
	return http::json_reply(services.spaces->ensure_space({
		.owner = event,
		.creator_id = request.user_id(),
		.choose_organizer = [&organization](SqlSession& session) { return choose_organizer(session, organization); },
		.operation = request.operation,
	}));
}

portus::Reply get_meeting_space(const MeetServices& services, MeetRequest& request) {
	const std::string& id = request.path_text("id");
	return http::json_reply(services.database->transact([&](SqlSession& session) {
		meetings::require_readable(session, actor_of(session, services, request), id);
		if (meetings::require_meeting(session, id).is_cancelled()) {
			return portus::Json::object({{"status", meetings::kMeetingCancelled}});
		}
		return space_json(find_space(session, {SpaceKind::Meeting, id}));
	}));
}

portus::Reply post_meeting_space(const MeetServices& services, MeetRequest& request) {
	const std::string& id = request.path_text("id");
	services.database->transact([&](SqlSession& session) {
		const meetings::Meeting meeting = meetings::require_meeting(session, id);
		meetings::require_owner(actor_of(session, services, request), meeting.owner_id);
		require_online_meeting(meeting);
	});
	return http::json_reply(services.spaces->ensure_space({
		.owner = {SpaceKind::Meeting, id},
		.creator_id = request.user_id(),
		.choose_organizer = [&id](SqlSession& session) { return choose_meeting_organizer(session, id); },
		.is_creator_only = true,
		.needs_creator_account = !request.caller.is_from_glab(),
		.operation = request.operation,
	}));
}

}
