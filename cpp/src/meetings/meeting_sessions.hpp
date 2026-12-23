#pragma once
// The logins of the meeting pages (MeetingSessions in scoped-sessions.ts; meetings-session.md §7.2). A browser only
// gets an opaque ID. The session behind it lives in this process: a restart signs everybody out, and two processes
// do not share sessions.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

#include "cernere/composite_client.hpp"
#include "cernere/composite_sessions.hpp"
#include "portus/util.hpp"

namespace aedilis::meetings {

inline constexpr std::int64_t kLoginAttemptMs = 300'000;
inline constexpr std::int64_t kMaxSessionMs = 900'000;
inline constexpr std::size_t kMaxLoginAttempts = 10'000;
inline constexpr std::size_t kMaxMeetingSessions = 10'000;

struct MeetingSession {
	std::string id;
	cernere::BoundServiceSession grant;	// holds a token: never log or return it
	std::int64_t expires_at = 0;		// never later than the grant
};

// Refusals are MeetingRefusal. Failures of Cernere come through as composite_client.hpp describes them.
// Thread-safety: thread-safe. Nothing is locked while Cernere is asked.
class MeetingSessions {
public:
	// CompositeClient::exchange.
	using Exchange = std::function<cernere::ExchangeResult(const std::string& code, const std::string& verifier)>;
	using Clock = std::function<std::int64_t()>;
	using Check = std::function<bool()>;

	MeetingSessions(Exchange exchange, cernere::AuthorityCall authority, Clock clock = &portus::now_ms);

	// Start a login in place of the browser's previous one. Returns the nonce that completes it. 429 when too many
	// logins are under way.
	[[nodiscard]] std::string begin_login(const std::optional<std::string>& previous_nonce);

	// C-5: exchange the PKCE code once and bind a session of our own that ends no later than the grant. The nonce is
	// used up before Cernere is asked, also when the outcome stays unknown. 403 for a login that cannot be completed,
	// 401 for one that was interrupted or has expired meanwhile, 429 when there are too many sessions.
	[[nodiscard]] MeetingSession complete_login(const std::string& nonce, const std::string& code,
		const std::string& verifier);

	// The session, after asking Cernere whether it is still valid. Any failure ends the session: it is never extended
	// and never comes back. 401 when there is none.
	[[nodiscard]] MeetingSession check(const std::string& id);

	// End the session and the login that is under way, here first and then at Cernere. A failure there does not bring
	// them back.
	void log_out(const std::optional<std::string>& id, const std::optional<std::string>& nonce);

	// C-6: have Cernere permit the operation and use up the permit, then check the session and authorize, and call
	// execute once. No request to Cernere follows authorize, so execute may open a transaction; inside it must check
	// is_current and the permissions again, because both may have changed. 401 when the session has ended.
	void run(const std::string& id, const cernere::ServiceOperation& operation, cernere::ServiceOperationRisk risk,
		const Check& authorize, const std::function<void(const Check& is_current)>& execute);

	// Forget everything. Logins that are under way fail.
	void close();

private:
	struct Attempt {
		std::int64_t expires_at = 0;
		bool is_claimed = false;
		bool is_cancelled = false;
		std::optional<std::string> session_id;	// set when the login has succeeded
	};
	struct Session {
		cernere::BoundServiceSession grant;
		std::int64_t expires_at = 0;
	};
	using SessionPointer = std::shared_ptr<Session>;

	[[nodiscard]] std::shared_ptr<Attempt> claim_attempt(const std::string& nonce, const std::string& code,
		const std::string& verifier);
	[[nodiscard]] MeetingSession sign_in(const std::string& nonce, Attempt& attempt, const std::string& code,
		const std::string& verifier);
	// Make the bound session known under its ID, unless the login has ended meanwhile.
	[[nodiscard]] MeetingSession publish(const std::string& nonce, Attempt& attempt, MeetingSession session,
		const std::string& exchanged_user_id);
	void revoke_quietly(const cernere::BoundServiceSession& grant) const noexcept;
	[[nodiscard]] SessionPointer find_current(const std::string& id);
	[[nodiscard]] bool is_current(const std::string& id, const SessionPointer& session);

	// The caller holds mutex_.
	[[nodiscard]] bool is_attempt_current(const std::string& nonce, const Attempt& attempt) const;
	[[nodiscard]] SessionPointer find_current_locked(const std::string& id);
	void cancel_attempt_locked(const std::string& nonce);
	void forget_expired_locked();

	const Exchange exchange_;
	const cernere::CompositeSessions service_sessions_;
	const Clock clock_;
	std::mutex mutex_;
	std::unordered_map<std::string, std::shared_ptr<Attempt>> attempts_;	// by nonce
	std::unordered_map<std::string, SessionPointer> sessions_;				// by session ID
};

}
