#include "meetings/discord_handlers.hpp"

#include <chrono>
#include <optional>
#include <string>

#include "booking_access/audience_store.hpp"
#include "http/node_reply.hpp"
#include "meetings/body_fields.hpp"
#include "meetings/concordia_handoff.hpp"
#include "meetings/device_store.hpp"
#include "meetings/meeting_cookies.hpp"
#include "meetings/meeting_refusal.hpp"
#include "meetings/meeting_store.hpp"
#include "meetings/ok_reply.hpp"
#include "portus/util.hpp"

namespace aedilis::meetings {

namespace {

using persistence::SqlSession;

// 404 for an unknown meeting, 403 for one that does not take answers without a login now.
void require_guest_meeting(SqlSession& session, const std::string& meeting_id) {
	const Meeting meeting = require_meeting(session, meeting_id);
	const booking_access::BookingAudience audience =
		booking_access::read_audience(session, booking_access::BookingResource::Meeting, meeting_id);
	if (meeting.state != kMeetingOpen || !meeting.accepts_guests
		|| audience.visibility != booking_access::Visibility::Public) {
		throw MeetingRefusal(403, "この予定ではDiscordからの回答を受け付けていません");
	}
}

}

portus::Reply post_discord_handoff(const MeetingServices& services, MeetingRequest& request) {
	const MeetingConfig& config = services.config;
	const std::string& meeting_id = request.meeting_id();
	require_guest_meeting(request.database, meeting_id);
	const portus::Json body = object_body(request.ctx);
	const std::string& code = body.at("code").as_string();
	if (!is_handoff_code(code)) {
		throw MeetingRefusal(400, "Discordの回答ボタンから新しいリンクを取得してください");
	}
	if (!config.discord_handoff) throw MeetingRefusal(503, "Discord本人確認は設定待ちです");
	const DiscordMember member = consume_discord_handoff(services.ask_concordia, *config.discord_handoff,
		{.code = code, .meeting_id = meeting_id, .audience = config.public_origin});
	const std::string device = request.database.transact([&](SqlSession& session) {
		// The organizer may have closed the meeting while Concordia was asked.
		require_guest_meeting(session, meeting_id);
		const std::int64_t now_ms = portus::now_ms();
		const std::string owner_id = ensure_discord_respondent(session, meeting_id, member, now_ms);
		return add_device(session, owner_id, std::chrono::seconds(kDiscordDeviceSeconds), now_ms);
	});
	request.reply_headers.push_back(discord_cookie(device, meeting_id, config.is_https));
	return http::json_reply(portus::Json::object({{"linked", true}, {"displayName", member.display_name}}));
}

portus::Reply delete_discord_session(const MeetingServices& services, MeetingRequest& request) {
	const std::string& meeting_id = request.meeting_id();
	const std::optional<std::string> cookie = read_cookie(request.ctx.headers, kDiscordCookie);
	if (find_device_identity(request.database, cookie, meeting_id, portus::now_ms())) {
		remove_device(request.database, *cookie);
	}
	request.reply_headers.push_back(expired_discord_cookie(meeting_id, services.config.is_https));
	return ok_reply();
}

}
