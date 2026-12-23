#include "meetings/login_handlers.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>

#include "http/node_reply.hpp"
#include "meetings/body_fields.hpp"
#include "meetings/meeting_cookies.hpp"
#include "meetings/meeting_refusal.hpp"
#include "meetings/ok_reply.hpp"
#include "portus/util.hpp"

namespace aedilis::meetings {

namespace {

// The session cookie needs HTTPS, so there are no logins without it.
MeetingSessions& require_sessions(const MeetingServices& services) {
	if (!services.config.is_https) {
		throw MeetingRefusal(503, "HTTPSとCernereログイン設定を確認してください");
	}
	return *services.sessions;
}

}

portus::Reply post_login_start(const MeetingServices& services, MeetingRequest& request) {
	const std::string nonce =
		require_sessions(services).begin_login(read_cookie(request.ctx.headers, kLoginNonceCookie));
	request.reply_headers.push_back(login_nonce_cookie(nonce));
	return http::json_reply(portus::Json::object({{"nonce", nonce}}));
}

portus::Reply post_login_completion(const MeetingServices& services, MeetingRequest& request) {
	MeetingSessions& sessions = require_sessions(services);
	const portus::Json body = object_body(request.ctx);
	const std::optional<std::string> nonce = read_cookie(request.ctx.headers, kLoginNonceCookie);
	const portus::Json& code = body.at("code");
	const portus::Json& verifier = body.at("verifier");
	if (!nonce || body.at("nonce").as_string() != *nonce || !code.is_string() || !verifier.is_string()) {
		throw MeetingRefusal(403, "ログインをやり直してください");
	}
	// The nonce cookie stays until the reply: a logout at the same time can still cancel this login.
	sessions.log_out(read_cookie(request.ctx.headers, kSessionCookie), std::nullopt);
	const MeetingSession session = sessions.complete_login(*nonce, code.as_string(), verifier.as_string());
	const std::int64_t lifetime = std::max<std::int64_t>(1, (session.expires_at - portus::now_ms()) / 1000);
	request.reply_headers.push_back(expired_login_nonce_cookie());
	request.reply_headers.push_back(session_cookie(session.id, lifetime));
	return ok_reply();
}

portus::Reply post_logout(const MeetingServices& services, MeetingRequest& request) {
	MeetingSessions& sessions = require_sessions(services);
	request.reply_headers.push_back(expired_session_cookie());
	request.reply_headers.push_back(expired_login_nonce_cookie());
	sessions.log_out(read_cookie(request.ctx.headers, kSessionCookie),
		read_cookie(request.ctx.headers, kLoginNonceCookie));
	return ok_reply();
}

}
