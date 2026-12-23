#include "support/glab_fixture.hpp"

#include <cstdint>
#include <utility>

#include "glab/glab_operation.hpp"
#include "glab/glab_routes.hpp"
#include "support/booking_assertion.hpp"

namespace aedilis::testing {

std::vector<facility::Facility> OneRoom::list() const {
	if (on_lookup) on_lookup();
	facility::Facility room;
	room.id = "room";
	room.name = "Room";
	return {room};
}

std::optional<facility::Facility> OneRoom::find(std::string_view id) const {
	std::vector<facility::Facility> rooms = list();
	if (rooms.front().id != id) return std::nullopt;
	return std::move(rooms.front());
}

GlabFixture::GlabFixture() {
	meetings.tables = tables;
	meetings.services->database = tables;
	const reservation::ReservationServices reservations{.database = tables, .facilities = room,
		.context_secret = std::string(kContextSecret),
		.local_to_utc = [](std::int64_t wall_ms) { return wall_ms; }};
	services = std::make_shared<glab::GlabServices>(glab::GlabServices{
		.delegations = cernere::CompositeDelegations(authority.function()),
		.admin_ids = {},
		.facilities = {.database = tables, .source = room},
		.reservations = reservations,
		.meetings = meetings.services,
		.meet = meet.services,
		.log = portus::Logger("app", portus::LogLevel::Info, {log}),
	});
}

ApiCall GlabFixture::prepare(const std::string& action, const std::string& user_id, ApiCall call,
	const portus::Json& groups) {
	call.headers.emplace_back("origin", "https://glab.example");
	if (call.method != "GET") call.headers.emplace_back("content-type", "application/json");
	return authority.approve(with_signed_groups(std::move(call), glab::kGlabPath, user_id, groups), glab::kGlabPath,
		action, user_id);
}

portus::Reply GlabFixture::deliver(ApiCall call) {
	disconnected_ = std::make_shared<std::atomic<bool>>(false);
	call.disconnected = disconnected_;
	return send_call(glab::glab_routes(services), glab::kGlabPath, call);
}

}
