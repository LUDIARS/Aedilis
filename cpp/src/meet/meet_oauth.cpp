#include "meet/meet_oauth.hpp"

#include <cstddef>
#include <optional>
#include <utility>

#include "cernere/composite_metadata.hpp"
#include "meet/authorization_url.hpp"
#include "meet/google_scopes.hpp"
#include "meet/oauth_cookie.hpp"
#include "meet/organizer_store.hpp"
#include "meet/redirect_uris.hpp"
#include "meet/return_path.hpp"
#include "meet/space_store.hpp"
#include "meetings/meeting_refusal.hpp"
#include "portus/crypto.hpp"
#include "portus/text.hpp"
#include "portus/util.hpp"

namespace aedilis::meet {

namespace {

using meetings::MeetingRefusal;

constexpr std::size_t kMaxCodeLength = 4096;
constexpr const char* kExpired = "Google認可が失効しました";

// 32 random bytes in base64url, for the state and the verifier.
std::string new_secret() {
	constexpr std::size_t kBytes = 32;
	return portus::base64url_encode(portus::random_bytes(kBytes));
}

bool is_secret(std::string_view text) noexcept {
	return cernere::is_capability(text);	// Cernere's have the same form
}

MeetingRefusal unknown_attempt() {
	return {403, "Google認可をやり直してください"};
}

void require_code(const std::string& code) {
	if (code.empty() || portus::utf16_length(code) > kMaxCodeLength) {
		throw MeetingRefusal(400, "Google認可がキャンセルされました");
	}
}

}

MeetOAuth::MeetOAuth(std::shared_ptr<persistence::SqlSession> database, MeetConfig config,
	std::shared_ptr<GoogleTokens> tokens, http::HttpCall call_google)
	: database_(std::move(database)),
	  config_(std::move(config)),
	  tokens_(std::move(tokens)),
	  call_google_(std::move(call_google)) {}

std::string MeetOAuth::begin(const MeetCaller& caller, GoogleRole role, std::string_view return_path,
	portus::HeaderList& reply_headers) const {
	Start started =
		start(caller, {role, std::nullopt}, page_return_path(return_path), config_.callback_uri(), MeetOperation{});
	reply_headers.push_back(oauth_cookie(started.state, config_.is_https()));
	return std::move(started.url);
}

std::string MeetOAuth::complete(const MeetCaller& caller, const portus::RequestContext& ctx,
	portus::HeaderList& reply_headers) const {
	const std::string state = ctx.query_first("state").value_or("");
	const std::string cookie = read_oauth_cookie(ctx.headers).value_or("");
	if (!is_secret(state) || !is_secret(cookie) || !portus::constant_time_equal(state, cookie)) throw unknown_attempt();
	const std::optional<OAuthAttempt> attempt =
		take_attempt(*database_, state, caller.identity.user_id, portus::now_ms());
	reply_headers.push_back(expired_oauth_cookie(config_.is_https()));
	if (!attempt || is_external_return(attempt->return_path)) throw MeetingRefusal(403, kExpired);
	if (!ctx.query_first("error").value_or("").empty()) throw MeetingRefusal(400, "Google認可がキャンセルされました");
	// A request through GLab speaks for an organization. This page does not, so its groups count for nothing here.
	connect_account({caller.identity, std::nullopt}, *attempt, ctx.query_first("code").value_or(""),
		config_.callback_uri(), MeetOperation{});
	return attempt->return_path;
}

std::string MeetOAuth::begin_at_glab(const MeetCaller& caller, const AuthorizationTarget& target,
	std::string_view redirect_uri, const MeetOperation& operation) const {
	const std::string allowed = require_redirect_uri(config_.glab_redirect_uris, redirect_uri);
	return start(caller, target, glab_return_path(allowed), allowed, operation).url;
}

AuthorizationTarget MeetOAuth::complete_at_glab(const MeetCaller& caller, const portus::Json& state,
	const portus::Json& code, const MeetOperation& operation) const {
	if (!is_secret(state.as_string())) throw unknown_attempt();
	operation.assert_current();
	const std::optional<OAuthAttempt> attempt =
		take_attempt(*database_, state.as_string(), caller.identity.user_id, portus::now_ms());
	const std::optional<std::string> started_at =
		attempt ? glab_redirect_uri(attempt->return_path) : std::nullopt;
	if (!started_at) throw MeetingRefusal(403, kExpired);
	// The list may have changed since the attempt was started.
	const std::string redirect_uri = require_redirect_uri(config_.glab_redirect_uris, *started_at);
	connect_account(caller, *attempt, code.as_string(), redirect_uri, operation);
	return decode_target(attempt->target);
}

MeetOAuth::Start MeetOAuth::start(const MeetCaller& caller, const AuthorizationTarget& target,
	const std::string& return_path, const std::string& redirect_uri, const MeetOperation& operation) const {
	if (!config_.is_configured()) throw MeetingRefusal(503, "管理者によるGoogle API設定が必要です");
	require_allowed(caller, target, "");
	const AuthorizationRequest request{config_.client_id, redirect_uri, new_secret(), new_secret()};
	operation.assert_current();
	save_attempt(*database_, request.state,
		{caller.identity.user_id, encode_target(target), request.verifier, return_path}, portus::now_ms());
	return {authorization_url(request, target.role), request.state};
}

void MeetOAuth::require_allowed(const MeetCaller& caller, const AuthorizationTarget& target,
	const std::string& not_allowed) const {
	const auto refuse = [&not_allowed](const char* sentence) {
		return MeetingRefusal(403, not_allowed.empty() ? sentence : not_allowed);
	};
	if (target.role == GoogleRole::Creator) {
		// Their stored token may host spaces, and this one could not.
		if (is_any_organizer(*database_, caller.identity.user_id)) {
			throw MeetingRefusal(409, "代表アカウントは代表用のGoogle再認可を利用してください");
		}
	} else if (target.organization_id) {
		if (!caller.represents(*target.organization_id)) throw refuse("組織の代表者のみ設定できます");
	} else if (!caller.identity.is_admin) {
		throw refuse("管理者のみ設定できます");
	}
}

void MeetOAuth::connect_account(const MeetCaller& caller, const OAuthAttempt& attempt, const std::string& code,
	const std::string& redirect_uri, const MeetOperation& operation) const {
	const AuthorizationTarget target = decode_target(attempt.target);
	const std::string& user_id = caller.identity.user_id;
	require_allowed(caller, target, kExpired);
	require_code(code);
	const GoogleAccount account =
		redeem_code(call_google_, config_, {code, attempt.verifier, redirect_uri}, operation);
	if (target.role == GoogleRole::Organizer && !account.can_host_spaces()) {
		throw MeetingRefusal(403, "Workspace管理アカウントでMeetの作成・設定権限を許可してください");
	}
	const portus::Json token = token_to_store(user_id, account, target.role);
	operation.assert_current();
	tokens_->store(user_id, token);
	if (target.role != GoogleRole::Organizer) return;
	operation.assert_current();
	if (target.organization_id) {
		save_organization_organizer(*database_, *target.organization_id, user_id, portus::now_ms());
	} else {
		save_main_organizer(*database_, user_id);
	}
}

portus::Json MeetOAuth::token_to_store(const std::string& user_id, const GoogleAccount& account,
	GoogleRole role) const {
	const portus::Json stored = tokens_->get(user_id);
	const bool is_same_account = google_subject(stored) == account.subject;
	// Google sends a refresh token only with the first consent, so the stored one of the same account stays in use.
	std::string refresh_token = account.refresh_token;
	if (refresh_token.empty() && is_same_account) refresh_token = stored.at("refreshToken").as_string();
	if (role == GoogleRole::Organizer && refresh_token.empty()) {
		throw MeetingRefusal(409, "管理アカウントでオフラインアクセスを再認可してください");
	}
	if (!is_same_account && is_google_account_in_use(*database_, user_id)) {
		throw MeetingRefusal(409, "作成済みMeetに紐づくGoogleアカウントは変更できません");
	}
	return portus::Json::object({
		{"accessToken", account.access_token},
		{"refreshToken", refresh_token.empty() ? portus::Json() : portus::Json(refresh_token)},
		{"expiresAt", account.expires_at},
		{"tokenType", "Bearer"},
		{"scope", account.scope.empty() ? std::string(kAccountScopes) : account.scope},
		{"metadata", portus::Json::object({
			{"subject", account.subject},
			{"email", account.email},
			{"emailVerified", true},
			{"meetOrganizer", role == GoogleRole::Organizer},
		})},
	});
}

}
