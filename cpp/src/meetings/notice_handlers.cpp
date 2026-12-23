#include "meetings/notice_handlers.hpp"

#include <utility>

#include "http/node_reply.hpp"
#include "meetings/body_fields.hpp"
#include "meetings/discord_identity.hpp"
#include "meetings/identity_store.hpp"
#include "meetings/meeting_refusal.hpp"
#include "meetings/notice_store.hpp"
#include "meetings/ok_reply.hpp"
#include "portus/util.hpp"

namespace aedilis::meetings {

namespace {

const std::string& require_user(const std::optional<std::string>& user_id) {
	if (!user_id) throw MeetingRefusal(401, "Cernereにログインしてください");
	return *user_id;
}

void require_notices(const MeetingServices& services) {
	if (!services.config.sends_notices) throw MeetingRefusal(503, "Discord通知は管理者による設定待ちです");
}

bool read_enabled(const portus::Json& body) {
	const portus::Json& enabled = body.at("enabled");
	if (!enabled.is_bool()) throw MeetingRefusal(400, "通知設定が不正です");
	return enabled.as_bool();
}

}

void prepare_notice_setting(const MeetingServices& services, const portus::RequestContext& ctx,
	const std::optional<std::string>& user_id) {
	const portus::Json body = object_body(ctx);
	const std::string& user = require_user(user_id);
	if (!read_enabled(body)) return;
	require_notices(services);
	static_cast<void>(linked_discord_id(services.ask_cernere, user));
}

portus::Reply post_notice_setting(const MeetingServices&, MeetingRequest& request) {
	const bool is_enabled = read_enabled(object_body(request.ctx));
	set_notices(request.database, require_user(request.actor.user_id()), is_enabled);
	return ok_reply();
}

portus::Reply get_notices(const MeetingServices&, MeetingRequest& request) {
	portus::Json items = portus::Json::array();
	for (portus::Json& notice : list_notices_of(request.database, require_user(request.actor.user_id()))) {
		items.push_back(std::move(notice));
	}
	return http::json_reply(portus::Json::object({{"items", std::move(items)}}));
}

void prepare_notice_retry(const MeetingServices& services, const portus::RequestContext&,
	const std::optional<std::string>& user_id) {
	const std::string& user = require_user(user_id);
	require_notices(services);
	static_cast<void>(linked_discord_id(services.ask_cernere, user));
}

portus::Reply post_notice_retry(const MeetingServices&, MeetingRequest& request) {
	retry_notices_of(request.database, require_user(request.actor.user_id()), portus::now_ms());
	return ok_reply();
}

}
