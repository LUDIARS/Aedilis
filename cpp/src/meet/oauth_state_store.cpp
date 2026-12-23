#include "meet/oauth_state_store.hpp"

#include "portus/crypto.hpp"

namespace aedilis::meet {

namespace {

std::string digest_of(std::string_view state) {
	return portus::hex(portus::sha256(state));
}

}

void save_attempt(persistence::SqlSession& session, std::string_view state, const OAuthAttempt& attempt,
	std::int64_t now_ms) {
	session.transact([&](persistence::SqlSession& transaction) {
		transaction.run("DELETE FROM meet_oauth_state WHERE expires_at<? OR user_id=?", {now_ms, attempt.user_id});
		transaction.run("INSERT INTO meet_oauth_state(state_hash,user_id,mode,verifier,expires_at,return_path) "
			"VALUES(?,?,?,?,?,?)",
			{digest_of(state), attempt.user_id, attempt.target, attempt.verifier, now_ms + kOAuthStateMs,
				attempt.return_path});
	});
}

std::optional<OAuthAttempt> take_attempt(persistence::SqlSession& session, std::string_view state,
	const std::string& user_id, std::int64_t now_ms) {
	return session.transact([&](persistence::SqlSession& transaction) -> std::optional<OAuthAttempt> {
		const std::optional<persistence::Row> row = transaction.get(
			"DELETE FROM meet_oauth_state WHERE state_hash=? AND user_id=? AND expires_at>? "
			"RETURNING user_id,mode,verifier,return_path", {digest_of(state), user_id, now_ms});
		if (!row) return std::nullopt;
		return OAuthAttempt{row->text("user_id"), row->text("mode"), row->text("verifier"), row->text("return_path")};
	});
}

}
