#include "meetings/meeting_sessions.hpp"

#include <algorithm>
#include <exception>
#include <utility>

#include "cernere/authority_http.hpp"
#include "meetings/meeting_refusal.hpp"
#include "portus/crypto.hpp"
#include "portus/text.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:bbe9a7f8 */
#include "../../contracts/meeting_login.hpp" /* augur-inject:contract-predicate:e1574576 */
#include "../../contracts/meeting_operation.hpp" /* augur-inject:contract-predicate:c50b32ed */

namespace aedilis::meetings {

namespace {

constexpr std::size_t kTokenBytes = 32;
constexpr std::size_t kMaxCodeLength = 2048;

// An unguessable ID of 43 characters.
std::string new_token() {
	return portus::base64url_encode(portus::random_bytes(kTokenBytes));
}

std::optional<std::int64_t> expiry_of(const cernere::BoundServiceSession& grant) {
	return portus::parse_iso8601_ms(grant.expires_at, {});
}

MeetingRefusal expired_login() {
	return {401, "ログインが失効しました"};
}

}

MeetingSessions::MeetingSessions(Exchange exchange, cernere::AuthorityCall authority, Clock clock)
	: exchange_(std::move(exchange)), service_sessions_(std::move(authority)), clock_(std::move(clock)) {}

std::string MeetingSessions::begin_login(const std::optional<std::string>& previous_nonce) {
	const std::scoped_lock lock(mutex_);
	if (previous_nonce) cancel_attempt_locked(*previous_nonce);
	forget_expired_locked();
	if (attempts_.size() >= kMaxLoginAttempts) throw MeetingRefusal(429, "時間をおいてログインしてください");
	std::string nonce = new_token();
	attempts_.emplace(nonce, std::make_shared<Attempt>(Attempt{.expires_at = clock_() + kLoginAttemptMs}));
	return nonce;
}

MeetingSession MeetingSessions::complete_login(const std::string& nonce, const std::string& code,
	const std::string& verifier) { return ::augur::invoke_observed(::augur::ContractSpec{"C-5", "5165a6e6", "src/meetings/meeting_sessions.cpp:47"}, aedilis::contracts::meeting_login, [&]() -> MeetingSession { /* augur-inject:contract-wrap:5165a6e6 */
	const std::shared_ptr<Attempt> attempt = claim_attempt(nonce, code, verifier);
	try {
		return sign_in(nonce, *attempt, code, verifier);
	} catch (...) {
		const std::scoped_lock lock(mutex_);
		attempts_.erase(nonce);
		throw;
	}
	// After a success the used nonce stays until it expires: a logout that still carries it can then end the session
	// whose cookie is on its way to the browser.
}, nonce, code, verifier); /* augur-inject:contract-end:5165a6e6 */ }

std::shared_ptr<MeetingSessions::Attempt> MeetingSessions::claim_attempt(const std::string& nonce,
	const std::string& code, const std::string& verifier) {
	const std::scoped_lock lock(mutex_);
	const auto found = attempts_.find(nonce);
	const bool is_open = found != attempts_.end() && !found->second->is_claimed
		&& is_attempt_current(nonce, *found->second);
	if (!is_open || !cernere::is_pkce_verifier(verifier) || code.empty() || portus::utf16_length(code) > kMaxCodeLength) {
		throw MeetingRefusal(403, "ログインをやり直してください");
	}
	found->second->is_claimed = true;
	return found->second;
}

MeetingSession MeetingSessions::sign_in(const std::string& nonce, Attempt& attempt, const std::string& code,
	const std::string& verifier) {
	const std::int64_t started_at = clock_();
	const cernere::ExchangeResult exchanged = exchange_(code, verifier);
	{
		const std::scoped_lock lock(mutex_);
		if (!is_attempt_current(nonce, attempt)) throw MeetingRefusal(401, "ログインが中断されました");
	}
	std::string id = new_token();
	cernere::BoundServiceSession grant = service_sessions_.bind(exchanged.project_token, id);
	try {
		return publish(nonce, attempt, {std::move(id), grant, started_at + kMaxSessionMs}, exchanged.user.id);
	} catch (...) {
		revoke_quietly(grant);
		throw;
	}
}

MeetingSession MeetingSessions::publish(const std::string& nonce, Attempt& attempt, MeetingSession session,
	const std::string& exchanged_user_id) {
	const std::scoped_lock lock(mutex_);
	const std::int64_t now = clock_();
	const std::optional<std::int64_t> expiry = expiry_of(session.grant);
	const bool is_valid = is_attempt_current(nonce, attempt) && session.grant.project_key == cernere::kProjectKey
		&& session.grant.user.id == exchanged_user_id && expiry && *expiry > now && *expiry <= now + kMaxSessionMs;
	if (!is_valid) throw expired_login();
	forget_expired_locked();
	if (sessions_.size() >= kMaxMeetingSessions) throw MeetingRefusal(429, "時間をおいてログインしてください");
	session.expires_at = std::min(*expiry, session.expires_at);
	sessions_.emplace(session.id, std::make_shared<Session>(Session{session.grant, session.expires_at}));
	attempt.session_id = session.id;
	return session;
}

void MeetingSessions::revoke_quietly(const cernere::BoundServiceSession& grant) const noexcept {
	try {
		service_sessions_.revoke(grant);
	} catch (const std::exception&) {
		// The grant ends at its own time, and no session here refers to it.
	}
}

MeetingSession MeetingSessions::check(const std::string& id) {
	const SessionPointer session = find_current(id);
	if (!session) throw expired_login();
	try {
		cernere::BoundServiceSession grant;
		{
			const std::scoped_lock lock(mutex_);
			grant = session->grant;
		}
		cernere::BoundServiceSession checked = service_sessions_.check(grant);

		const std::scoped_lock lock(mutex_);
		const std::optional<std::int64_t> expiry = expiry_of(checked);
		const bool is_valid = find_current_locked(id) == session && checked.project_key == cernere::kProjectKey && expiry
			&& *expiry <= expiry_of(session->grant).value_or(0);
		if (!is_valid) throw expired_login();
		session->expires_at = std::min(session->expires_at, *expiry);
		session->grant = std::move(checked);
		return {id, session->grant, session->expires_at};
	} catch (...) {
		const std::scoped_lock lock(mutex_);
		sessions_.erase(id);
		throw;
	}
}

void MeetingSessions::log_out(const std::optional<std::string>& id, const std::optional<std::string>& nonce) {
	std::optional<cernere::BoundServiceSession> ended;
	std::optional<cernere::BoundServiceSession> ended_with_nonce;
	{
		const std::scoped_lock lock(mutex_);
		if (id) {
			// Also an expired session is ended at Cernere.
			if (const auto found = sessions_.find(*id); found != sessions_.end()) {
				ended = found->second->grant;
				sessions_.erase(found);
			}
		}
		if (nonce) {
			const auto attempt = attempts_.find(*nonce);
			if (attempt != attempts_.end() && attempt->second->session_id) {
				const auto found = sessions_.find(*attempt->second->session_id);
				if (found != sessions_.end()) ended_with_nonce = found->second->grant;
			}
			cancel_attempt_locked(*nonce);
		}
	}
	if (ended) service_sessions_.revoke(*ended);
	if (ended_with_nonce) service_sessions_.revoke(*ended_with_nonce);
}

void MeetingSessions::run(const std::string& id, const cernere::ServiceOperation& operation,
	cernere::ServiceOperationRisk risk, const Check& authorize,
	const std::function<void(const Check& is_current)>& execute) { return ::augur::invoke_observed(::augur::ContractSpec{"C-6", "00871a11", "src/meetings/meeting_sessions.cpp:167"}, aedilis::contracts::meeting_operation, [&]() -> void { /* augur-inject:contract-wrap:00871a11 */
	const SessionPointer session = find_current(id);
	if (!session) throw expired_login();
	cernere::BoundServiceSession grant;
	{
		const std::scoped_lock lock(mutex_);
		grant = session->grant;
	}
	const Check is_still_current = [this, &id, &session] { return is_current(id, session); };
	const auto may_run = [&is_still_current, &authorize](const cernere::ServiceOperationDecision&) {
		return is_still_current() && authorize() && is_still_current();
	};
	service_sessions_.run(grant, operation, risk, may_run, [&is_still_current, &execute] {
		if (!is_still_current()) throw expired_login();
		execute(is_still_current);
	});
}, id, operation, risk, authorize, execute); /* augur-inject:contract-end:00871a11 */ }

void MeetingSessions::close() {
	const std::scoped_lock lock(mutex_);
	for (const auto& [nonce, attempt] : attempts_) attempt->is_cancelled = true;
	attempts_.clear();
	sessions_.clear();
}

MeetingSessions::SessionPointer MeetingSessions::find_current(const std::string& id) {
	const std::scoped_lock lock(mutex_);
	return find_current_locked(id);
}

bool MeetingSessions::is_current(const std::string& id, const SessionPointer& session) {
	return find_current(id) == session;
}

bool MeetingSessions::is_attempt_current(const std::string& nonce, const Attempt& attempt) const {
	const auto found = attempts_.find(nonce);
	return found != attempts_.end() && found->second.get() == &attempt && !attempt.is_cancelled
		&& attempt.expires_at > clock_();
}

MeetingSessions::SessionPointer MeetingSessions::find_current_locked(const std::string& id) {
	const auto found = sessions_.find(id);
	if (found == sessions_.end()) return nullptr;
	if (found->second->expires_at > clock_()) return found->second;
	sessions_.erase(found);
	return nullptr;
}

void MeetingSessions::cancel_attempt_locked(const std::string& nonce) {
	const auto found = attempts_.find(nonce);
	if (found == attempts_.end()) return;
	found->second->is_cancelled = true;
	// The grant of a session that is dropped here ends at its own time.
	if (found->second->session_id) sessions_.erase(*found->second->session_id);
	attempts_.erase(found);
}

void MeetingSessions::forget_expired_locked() {
	const std::int64_t now = clock_();
	std::erase_if(attempts_, [now](const auto& entry) { return entry.second->expires_at <= now; });
	std::erase_if(sessions_, [now](const auto& entry) { return entry.second->expires_at <= now; });
}

}
