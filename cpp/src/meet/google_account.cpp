#include "meet/google_account.hpp"

#include <algorithm>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "http/form_text.hpp"
#include "http/request_body.hpp"
#include "meet/google_http.hpp"
#include "meet/google_scopes.hpp"
#include "meet/google_token_endpoint.hpp"
#include "meet/token_lifetime.hpp"
#include "meetings/meeting_refusal.hpp"
#include "portus/util.hpp"

namespace aedilis::meet {

namespace {

using meetings::MeetingRefusal;

constexpr const char* kUserInfoUrl = "https://openidconnect.googleapis.com/v1/userinfo";

GoogleAccount exchange(const http::HttpCall& call, const MeetConfig& config, const AuthorizationCode& code,
	const MeetOperation& operation) {
	const portus::Json answer = google_json(call, kGoogleTokenUrl, token_request(http::form_text({
		{"grant_type", "authorization_code"},
		{"code", code.code},
		{"code_verifier", code.verifier},
		{"client_id", config.client_id},
		{"client_secret", config.client_secret},
		{"redirect_uri", code.redirect_uri},
	})), operation);
	GoogleAccount account;
	account.access_token = answer.at("access_token").as_string();
	const std::optional<double> lifetime = read_lifetime(answer);
	if (account.access_token.empty() || !lifetime) throw MeetingRefusal(503, "Googleの認可応答が不正です");
	account.refresh_token = answer.at("refresh_token").as_string();
	account.scope = answer.at("scope").as_string();
	account.expires_at = expiry_time(portus::now_ms(), *lifetime);
	return account;
}

}

bool GoogleAccount::can_host_spaces() const {
	const std::vector<std::string> scopes = portus::split(scope, ' ');
	return is_workspace && std::ranges::all_of(kSpaceScopes, [&scopes](std::string_view needed) {
		return std::ranges::find(scopes, needed) != scopes.end();
	});
}

GoogleAccount redeem_code(const http::HttpCall& call, const MeetConfig& config, const AuthorizationCode& code,
	const MeetOperation& operation) {
	operation.assert_current();
	GoogleAccount account = exchange(call, config, code, operation);
	operation.assert_current();
	portus::FetchRequest request;
	request.headers = {{"authorization", "Bearer " + account.access_token}};
	const portus::Json person = google_json(call, kUserInfoUrl, std::move(request), operation);
	account.subject = person.at("sub").as_string();
	account.email = person.at("email").as_string();
	account.is_workspace = http::is_truthy(person.at("hd"));
	if (account.subject.empty() || account.email.empty() || !person.at("email_verified").as_bool()) {
		throw MeetingRefusal(403, "確認済みのGoogleメールアドレスが必要です");
	}
	return account;
}

}
