#include "meetings/meeting_view.hpp"

#include <utility>

#include "booking_access/audience_store.hpp"
#include "meetings/glab_handoff_store.hpp"
#include "meetings/meeting_guard.hpp"
#include "meetings/meeting_store.hpp"
#include "meetings/response_store.hpp"

namespace aedilis::meetings {

namespace {

portus::Json response_json(const MeetingResponse& response, const MeetingActor& actor) {
	return portus::Json::object({
		{"id", response.id},
		{"name", response.name},
		{"comment", response.comment},
		{"topic", response.topic},
		{"answers", parse_stored_json(response.answers_json)},
		{"defaultOnline", response.is_online_by_default},
		{"online", parse_stored_json(response.online_json)},
		{"revision", response.revision},
		{"canEdit", actor.owns(response.owner_id)},
	});
}

portus::Json discord_respondent_json(const MeetingActor& actor) {
	if (!actor.discord_name) return {};
	return portus::Json::object({{"displayName", *actor.discord_name}});
}

}

portus::Json meeting_view(persistence::SqlSession& session, const std::string& id, const MeetingActor& actor) {
	require_readable(session, actor, id);
	const Meeting meeting = require_meeting(session, id);
	portus::Json responses = portus::Json::array();
	for (const MeetingResponse& response : list_responses(session, id)) {
		responses.push_back(response_json(response, actor));
	}

	portus::Json view = portus::Json::object();
	booking_access::add_audience(view,
		booking_access::read_audience(session, booking_access::BookingResource::Meeting, id));
	view.set("id", meeting.id);
	view.set("title", meeting.title);
	view.set("description", meeting.description);
	view.set("organizerName", meeting.organizer_name);
	view.set("onlineAllowed", meeting.is_online_allowed);
	view.set("guestResponses", meeting.accepts_guests);
	view.set("slots", parse_stored_json(meeting.slots_json));
	view.set("venues", parse_stored_json(meeting.venues_json));
	view.set("state", meeting.state);
	view.set("selectedSlot", meeting.selected_slot ? portus::Json(*meeting.selected_slot) : portus::Json());
	view.set("revision", meeting.revision);
	view.set("canManage", actor.owns(meeting.owner_id));
	view.set("glabHandoff", find_glab_snapshot(session, id).has_value());
	view.set("discordRespondent", discord_respondent_json(actor));
	view.set("responses", std::move(responses));
	return view;
}

}
