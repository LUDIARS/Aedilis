#include "cernere/composite_credential.hpp"

#include <exception>
#include <utility>

#include "cernere/composite_error.hpp"
#include "portus/util.hpp"

namespace aedilis::cernere {

namespace {

constexpr const char* kDisposedMessage = "Composite is disposed";
constexpr double kRenewBeforeExpirySeconds = 60;

}

CompositeCredential::CompositeCredential(ProjectCredentials credentials, http::HttpCall call,
	portus::FetchCancelFlag cancel)
	: credentials_(std::move(credentials)), call_(std::move(call)), cancel_(std::move(cancel)) {}

std::string CompositeCredential::get() {
	std::promise<std::string> result;
	std::shared_future<std::string> running;
	{
		const std::scoped_lock lock(mutex_);
		if (is_disposed_) throw CompositeError(kDisposedMessage);
		if (token_.expires_at_ms > static_cast<double>(portus::now_ms())) return token_.value;
		running = running_login_;
		if (!running.valid()) running_login_ = result.get_future().share();
	}
	if (running.valid()) return running.get();
	try {
		const Token token = log_in();
		finish_login(token);
		result.set_value(token.value);
		return token.value;
	} catch (...) {
		abandon_login();
		result.set_exception(std::current_exception());
		throw;
	}
}

void CompositeCredential::discard(const std::string& token) {
	const std::scoped_lock lock(mutex_);
	if (token_.value == token) token_ = {};
}

void CompositeCredential::dispose() {
	const std::scoped_lock lock(mutex_);
	is_disposed_ = true;
	token_ = {};
}

CompositeCredential::Token CompositeCredential::log_in() const {
	const portus::FetchResponse response = request_project_login(call_, credentials_, cancel_);
	if (!response.ok()) {
		throw CompositeError("Cernere project authentication failed (" + std::to_string(response.status) + ")");
	}
	const portus::Json value = response_json(response);
	const portus::Json& expires_in = value.at("expiresIn");
	const bool is_valid = value.at("tokenType").as_string() == "project" && value.at("accessToken").is_string()
		&& expires_in.is_number() && expires_in.as_number() > kRenewBeforeExpirySeconds
		&& value.at("project").at("key").as_string() == kProjectKey;
	if (!is_valid) throw CompositeError("Invalid project credential response");
	const double lifetime_ms = (expires_in.as_number() - kRenewBeforeExpirySeconds) * 1000;
	return {value.at("accessToken").as_string(), static_cast<double>(portus::now_ms()) + lifetime_ms};
}

void CompositeCredential::finish_login(const Token& token) {
	const std::scoped_lock lock(mutex_);
	if (is_disposed_) throw CompositeError(kDisposedMessage);
	token_ = token;
	running_login_ = {};
}

void CompositeCredential::abandon_login() {
	const std::scoped_lock lock(mutex_);
	running_login_ = {};
}

}
