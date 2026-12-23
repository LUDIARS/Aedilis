#include "meetings/meeting_handlers.hpp"

#include <optional>
#include <set>
#include <string>
#include <utility>

#include "booking_access/audience_store.hpp"
#include "http/node_reply.hpp"
#include "meetings/actor_resolution.hpp"
#include "meetings/body_fields.hpp"
#include "meetings/facility_check.hpp"
#include "meetings/meeting_changes.hpp"
#include "meetings/meeting_guard.hpp"
#include "meetings/meeting_input.hpp"
#include "meetings/meeting_refusal.hpp"
#include "meetings/meeting_store.hpp"
#include "meetings/meeting_view.hpp"
#include "meetings/ok_reply.hpp"
#include "meetings/participation_policy.hpp"
#include "portus/util.hpp"

namespace aedilis::meetings {

namespace {

using booking_access::BookingAudience;
using booking_access::BookingResource;
using persistence::SqlSession;

portus::Reply items_reply(portus::Json items) {
	return http::json_reply(portus::Json::object({{"items", std::move(items)}}));
}

BookingAudience requested_audience(const portus::Json& body, const MeetingActor& actor,
	const std::optional<BookingAudience>& current = std::nullopt) {
	try {
		return booking_access::parse_audience(body, actor.principal, current);
	} catch (const booking_access::InvalidAudience&) {
		throw MeetingRefusal(403, "公開範囲と所属を確認してください");
	}
}

// Whether the list of meetings may mention this one.
bool is_listed(SqlSession& session, const MeetingActor& actor, const MeetingOwner& meeting) {
	const std::optional<BookingAudience> audience =
		booking_access::find_audience(session, BookingResource::Meeting, meeting.meeting_id);
	const bool is_owner = actor.owns(meeting.owner_id);
	// A meeting from before audiences can be opened with its link, but it was never listed for others.
	if (!audience) return is_owner;
	return booking_access::can_read_booking(*audience, actor.principal, is_owner);
}

}

portus::Reply get_own_meetings(const MeetingServices&, MeetingRequest& request) {
	portus::Json items = portus::Json::array();
	std::set<std::string> seen;
	for (const MeetingIdentity& identity : request.actor.identities) {
		for (portus::Json& meeting : list_meetings_of(request.database, identity.id)) {
			const std::string id = meeting.at("id").as_string();
			if (seen.contains(id)) continue;
			const std::string owner_id = require_meeting(request.database, id).owner_id;
			if (!can_read_meeting(request.database, request.actor, id, owner_id)) continue;
			seen.insert(id);
			items.push_back(std::move(meeting));
		}
	}
	return items_reply(std::move(items));
}

portus::Reply get_meetings(const MeetingServices&, MeetingRequest& request) {
	return items_reply(request.database.transact([&request](SqlSession& session) {
		portus::Json items = portus::Json::array();
		for (const MeetingOwner& meeting : list_recent_meetings(session)) {
			if (!is_listed(session, request.actor, meeting)) continue;
			items.push_back(meeting_view(session, meeting.meeting_id, request.actor));
		}
		return items;
	}));
}

portus::Reply post_meeting(const MeetingServices& services, MeetingRequest& request) {
	const portus::Json body = object_body(request.ctx);
	MeetingInput input = read_meeting_input(body);
	const std::string id = request.database.transact([&](SqlSession& session) {
		const std::int64_t now_ms = portus::now_ms();
		check_facilities(session, *services.facilities, input.venues, now_ms);
		require_registered_organizer(request.actor);
		ensure_identity(session, request.actor, services.config.is_https, request.reply_headers, now_ms);
		const BookingAudience audience = requested_audience(body, request.actor);
		input.accepts_guests = resolve_guest_setting(input.accepts_guests, audience.visibility);
		return create_meeting(session, input, audience, request.actor, now_ms);
	});
	return http::json_reply(portus::Json::object({{"id", id}}), 201);
}

portus::Reply get_meeting(const MeetingServices&, MeetingRequest& request) {
	return http::json_reply(request.database.transact([&request](SqlSession& session) {
		return meeting_view(session, request.meeting_id(), request.actor);
	}));
}

portus::Reply patch_meeting(const MeetingServices& services, MeetingRequest& request) {
	const portus::Json body = object_body(request.ctx);
	MeetingInput input = read_meeting_input(body);
	const std::string& id = request.meeting_id();
	request.database.transact([&](SqlSession& session) {
		const std::int64_t now_ms = portus::now_ms();
		check_facilities(session, *services.facilities, input.venues, now_ms);
		const BookingAudience audience = requested_audience(body, request.actor,
			booking_access::read_audience(session, BookingResource::Meeting, id));
		input.accepts_guests = resolve_guest_setting(input.accepts_guests, audience.visibility,
			require_meeting(session, id).accepts_guests);
		change_meeting(session, id, input, audience, read_revision(body.at("revision")), request.actor, now_ms);
	});
	return ok_reply();
}

portus::Reply post_final_date(const MeetingServices&, MeetingRequest& request) {
	const portus::Json body = object_body(request.ctx);
	const std::string slot_id = read_text(body.at("slotId"), kMaxSlotIdLength, TextRule::Required);
	const std::int64_t revision = read_revision(body.at("revision"));
	request.database.transact([&](SqlSession& session) {
		finalize_meeting(session, request.meeting_id(), slot_id, revision, request.actor, portus::now_ms());
	});
	return ok_reply();
}

portus::Reply delete_meeting(const MeetingServices&, MeetingRequest& request) {
	const std::int64_t revision = read_revision(object_body(request.ctx).at("revision"));
	request.database.transact([&](SqlSession& session) {
		cancel_meeting(session, request.meeting_id(), revision, request.actor, portus::now_ms());
	});
	return ok_reply();
}

}
