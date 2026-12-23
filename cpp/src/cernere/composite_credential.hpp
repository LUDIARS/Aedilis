#pragma once
// Aedilis' project credential for the Composite authority (auth.md §4.4 E4): fetched on first use, kept until a
// minute before it expires, and fetched once when several threads need it together.
// Port of @ludiars/cernere-composite, see composite_error.hpp.
#include <future>
#include <mutex>
#include <string>

#include "cernere/authority_http.hpp"

namespace aedilis::cernere {

// Thread-safety: thread-safe.
class CompositeCredential {
public:
	CompositeCredential(ProjectCredentials credentials, http::HttpCall call, portus::FetchCancelFlag cancel);

	// The bearer token. Blocks while a login is running. A failed login is thrown to every waiting caller and the
	// next call tries again. Throws CompositeError, portus::FetchError or portus::JsonError.
	[[nodiscard]] std::string get();

	// Forget this token after Cernere answered 401 to it. A newer token stays.
	void discard(const std::string& token);

	// Forget the token and refuse every later get().
	void dispose();

private:
	struct Token {
		std::string value;
		double expires_at_ms = 0;
	};

	[[nodiscard]] Token log_in() const;
	// Store the result of the running login. Throws when disposed meanwhile.
	void finish_login(const Token& token);
	void abandon_login();

	const ProjectCredentials credentials_;
	const http::HttpCall call_;
	const portus::FetchCancelFlag cancel_;

	std::mutex mutex_;
	Token token_;
	std::shared_future<std::string> running_login_;	// valid only while a login is running
	bool is_disposed_ = false;
};

}
