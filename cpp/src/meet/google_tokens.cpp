#include "meet/google_tokens.hpp"

#include <cstdint>
#include <exception>
#include <utility>

#include "http/form_text.hpp"
#include "http/request_body.hpp"
#include "meet/google_http.hpp"
#include "meet/google_token_endpoint.hpp"
#include "meet/token_lifetime.hpp"
#include "meetings/meeting_refusal.hpp"
#include "portus/text.hpp"
#include "portus/util.hpp"

namespace aedilis::meet {

namespace {

using meetings::MeetingRefusal;

constexpr const char* kCernereModule = "managed_project";
constexpr const char* kProvider = "google";
constexpr std::int64_t kRefreshAheadMs = 60'000;

bool is_fresh(const portus::Json& token) {
	const std::optional<std::int64_t> expires_at = portus::parse_iso8601_ms(token.at("expiresAt").as_string());
	return expires_at && *expires_at > portus::now_ms() + kRefreshAheadMs;
}

}

const std::string& google_subject(const portus::Json& token) {
	return token.at("metadata").at("subject").as_string();
}

GoogleTokens::GoogleTokens(cernere::ProjectRequest ask_cernere, http::HttpCall call_google, std::string client_id,
	std::string client_secret)
	: ask_cernere_(std::move(ask_cernere)),
	  call_google_(std::move(call_google)),
	  client_id_(std::move(client_id)),
	  client_secret_(std::move(client_secret)) {}

portus::Json GoogleTokens::get(const std::string& user_id) const {
	try {
		return ask_cernere_(kCernereModule, "get_oauth_token",
			portus::Json::object({{"userId", user_id}, {"provider", kProvider}}));
	} catch (const cernere::ProjectRequestError&) {
		throw MeetingRefusal(503, "CrのGoogle連携情報を取得できません");
	}
}

void GoogleTokens::store(const std::string& user_id, const portus::Json& token) const {
	portus::Json payload = portus::Json::object({{"userId", user_id}, {"provider", kProvider}});
	for (const auto& [name, value] : token.members()) payload.set(name, value);
	try {
		static_cast<void>(ask_cernere_(kCernereModule, "store_oauth_token", payload));
	} catch (const cernere::ProjectRequestError&) {
		throw MeetingRefusal(503, "CrにGoogle認可を保存できません");
	}
}

std::optional<std::string> GoogleTokens::find_email(const std::string& user_id) const {
	const portus::Json token = get(user_id);
	const portus::Json& account = token.at("metadata");
	const std::string& email = account.at("email").as_string();
	if (!http::is_truthy(account.at("emailVerified")) || google_subject(token).empty() || email.empty()) {
		return std::nullopt;
	}
	return email;
}

std::string GoogleTokens::email(const std::string& user_id) const {
	std::optional<std::string> email = find_email(user_id);
	if (!email) throw MeetingRefusal(409, "Googleアカウントを確認してください");
	return std::move(*email);
}

std::string GoogleTokens::access_token(const std::string& user_id) {
	std::promise<std::string> mine;
	std::shared_future<std::string> theirs;
	{
		const std::scoped_lock lock(mutex_);
		const auto found = refreshes_.find(user_id);
		if (found != refreshes_.end()) {
			theirs = found->second;
		} else {
			refreshes_.emplace(user_id, mine.get_future().share());
		}
	}
	if (theirs.valid()) return theirs.get();

	const auto forget = [this, &user_id] {
		const std::scoped_lock lock(mutex_);
		refreshes_.erase(user_id);
	};
	try {
		std::string token = current_or_new_token(user_id);
		forget();
		mine.set_value(token);
		return token;
	} catch (...) {
		forget();
		mine.set_exception(std::current_exception());
		throw;
	}
}

std::string GoogleTokens::current_or_new_token(const std::string& user_id) const {
	portus::Json token = get(user_id);
	if (!http::is_truthy(token.at("metadata").at("meetOrganizer"))) {
		throw MeetingRefusal(409, "管理アカウントのGoogle認可が必要です");
	}
	const std::string& access_token = token.at("accessToken").as_string();
	if (!access_token.empty() && is_fresh(token)) return access_token;
	return refresh(user_id, std::move(token));
}

std::string GoogleTokens::refresh(const std::string& user_id, portus::Json token) const {
	const std::string refresh_token = token.at("refreshToken").as_string();
	if (refresh_token.empty()) throw MeetingRefusal(409, "管理アカウントでGoogleを再認可してください");
	const portus::Json answer = google_json(call_google_, kGoogleTokenUrl, token_request(http::form_text({
		{"grant_type", "refresh_token"},
		{"refresh_token", refresh_token},
		{"client_id", client_id_},
		{"client_secret", client_secret_},
	})), MeetOperation{});
	std::string access_token = answer.at("access_token").as_string();
	const std::optional<double> lifetime = read_lifetime(answer);
	if (access_token.empty() || !lifetime) throw MeetingRefusal(503, "Google認可の更新に失敗しました");

	const std::string& new_refresh_token = answer.at("refresh_token").as_string();
	token.set("accessToken", access_token);
	token.set("refreshToken", new_refresh_token.empty() ? refresh_token : new_refresh_token);
	token.set("expiresAt", expiry_time(portus::now_ms(), *lifetime));
	store(user_id, token);
	return access_token;
}

}
